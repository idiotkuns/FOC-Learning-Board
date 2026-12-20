package com.example.focscope;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;

/**
 * 解析 STM32 下传的遥测帧和命令回复。
 *
 * 遥测帧 V2（47 字节）：
 *   AA 55 82 29 | 41 字节负载 | CRC16 低字节 | CRC16 高字节
 * 负载全部为小端序，CRC16 为 CCITT-FALSE。
 * 同一串口上还会收到 "OK ..." / "ERR ..." 等 ASCII 文本回复。
 */
public final class FocProtocol {

    public static final int HEADER_0 = 0xAA;
    public static final int HEADER_1 = 0x55;
    public static final int TYPE_TELEMETRY = 0x82;
    public static final int PAYLOAD_LEN = 41;
    public static final int FRAME_LEN = 47;
    public static final int MODE_STOP = 0;
    public static final int MODE_CAL = 1;
    public static final int MODE_ALIGN = 2;
    public static final int MODE_OPEN = 3;
    public static final int MODE_TORQUE = 4;
    public static final int MODE_SPEED = 5;
    public static final int MODE_POS = 6;

    private FocProtocol() {
    }

    public interface Listener {
        void onTelemetry(Telemetry telemetry);

        void onLine(String line);
    }

    /** 与固件 foc_telemetry.h 的 41 字节 V2 负载一一对应。 */
    public static final class Telemetry {
        public int seq;
        public int mode;
        public int flags;
        public int encoderStatus;
        public int polePairs;
        public int direction;
        public float ia;
        public float ib;
        public float ic;
        public float id;
        public float iq;
        public float iqRef;
        public float vd;
        public float vq;
        public float speedRpm;
        public float mechanicalDeg;
        public float electricalDeg;
        public float target;
        public float dutyA;
        public float dutyB;
        public float dutyC;
        public float vbus;
        public float currentLimit;

        public boolean calibrated() {
            return (flags & 0x01) != 0;
        }

        public boolean aligned() {
            return (flags & 0x02) != 0;
        }

        public boolean encoderValid() {
            return (flags & 0x04) != 0;
        }
    }

    public static String modeName(int mode) {
        switch (mode) {
            case MODE_STOP:
                return "STOP";
            case MODE_CAL:
                return "CAL";
            case MODE_ALIGN:
                return "ALIGN";
            case MODE_OPEN:
                return "OPEN";
            case MODE_TORQUE:
                return "TORQUE";
            case MODE_SPEED:
                return "SPEED";
            case MODE_POS:
                return "POS";
            default:
                return "MODE " + mode;
        }
    }

    /** 流式解析器；可以在蓝牙读线程中持续调用。 */
    public static final class Parser {
        private byte[] buffer = new byte[512];
        private int length = 0;

        public void feed(byte[] data, int count, Listener listener) {
            if (data == null || count <= 0) {
                return;
            }
            if (length + count > buffer.length) {
                int newLength = buffer.length;
                while (newLength < length + count && newLength < 4096) {
                    newLength *= 2;
                }
                if (newLength > buffer.length) {
                    byte[] bigger = new byte[newLength];
                    System.arraycopy(buffer, 0, bigger, 0, length);
                    buffer = bigger;
                }
            }
            int copy = Math.min(count, buffer.length - length);
            System.arraycopy(data, 0, buffer, length, copy);
            length += copy;
            parse(listener);
        }

        public void reset() {
            length = 0;
        }

        private void parse(Listener listener) {
            while (length > 0) {
                if ((buffer[0] & 0xFF) == HEADER_0) {
                    if (length < 2) {
                        return;
                    }
                    if ((buffer[1] & 0xFF) != HEADER_1) {
                        consume(1);
                        continue;
                    }
                    if (length < 4) {
                        return;
                    }
                    if ((buffer[2] & 0xFF) != TYPE_TELEMETRY
                            || (buffer[3] & 0xFF) != PAYLOAD_LEN) {
                        consume(1);
                        continue;
                    }
                    if (length < FRAME_LEN) {
                        return;
                    }
                    int expected = (buffer[45] & 0xFF) | ((buffer[46] & 0xFF) << 8);
                    if (crc16(buffer, 2, 2 + PAYLOAD_LEN) != expected) {
                        // 丢弃一个字节后重新寻找帧头，避免误吞后续有效数据。
                        consume(1);
                        continue;
                    }
                    Telemetry telemetry = parseTelemetry(buffer);
                    consume(FRAME_LEN);
                    listener.onTelemetry(telemetry);
                    continue;
                }

                int newline = indexOf((byte) 0x0A, 0, length);
                if (newline >= 0) {
                    String line = new String(buffer, 0, newline, StandardCharsets.US_ASCII).trim();
                    consume(newline + 1);
                    if (!line.isEmpty()) {
                        listener.onLine(line);
                    }
                    continue;
                }

                int sync = indexOfHeader(0, length);
                if (sync > 0) {
                    boolean printable = true;
                    for (int i = 0; i < sync; i++) {
                        int c = buffer[i] & 0xFF;
                        if (c < 0x20 && c != '\r' && c != '\n' && c != '\t') {
                            printable = false;
                            break;
                        }
                    }
                    if (printable) {
                        String line = new String(buffer, 0, sync, StandardCharsets.US_ASCII).trim();
                        if (!line.isEmpty()) {
                            listener.onLine(line);
                        }
                    }
                    consume(sync);
                    continue;
                }

                if (length > 1024) {
                    // 长时间找不到帧头和换行，丢掉最旧数据，防止缓存无限增长。
                    consume(128);
                    continue;
                }

                int first = buffer[0] & 0xFF;
                if (first < 0x20 && first != '\r' && first != '\n' && first != '\t') {
                    consume(1);
                    continue;
                }
                return;
            }
        }

        private void consume(int count) {
            if (count <= 0) {
                return;
            }
            if (count >= length) {
                length = 0;
                return;
            }
            System.arraycopy(buffer, count, buffer, 0, length - count);
            length -= count;
        }

        private int indexOf(byte value, int start, int end) {
            for (int i = start; i < end; i++) {
                if (buffer[i] == value) {
                    return i;
                }
            }
            return -1;
        }

        private int indexOfHeader(int start, int end) {
            for (int i = start; i + 3 < end; i++) {
                if ((buffer[i] & 0xFF) == HEADER_0
                        && (buffer[i + 1] & 0xFF) == HEADER_1
                        && (buffer[i + 2] & 0xFF) == TYPE_TELEMETRY
                        && (buffer[i + 3] & 0xFF) == PAYLOAD_LEN) {
                    return i;
                }
            }
            return -1;
        }
    }

    private static Telemetry parseTelemetry(byte[] frame) {
        ByteBuffer p = ByteBuffer.wrap(frame, 4, PAYLOAD_LEN).order(ByteOrder.LITTLE_ENDIAN);
        Telemetry t = new Telemetry();
        t.seq = p.getShort() & 0xFFFF;
        t.mode = p.get() & 0xFF;
        t.flags = p.get() & 0xFF;
        t.encoderStatus = p.get() & 0xFF;
        t.polePairs = p.get() & 0xFF;
        t.direction = p.get();
        p.get(); // reserved

        t.ia = p.getShort() / 1000.0f;
        t.ib = p.getShort() / 1000.0f;
        t.ic = p.getShort() / 1000.0f;
        t.id = p.getShort() / 1000.0f;
        t.iq = p.getShort() / 1000.0f;
        t.iqRef = p.getShort() / 1000.0f;
        t.vd = p.getShort() / 1000.0f;
        t.vq = p.getShort() / 1000.0f;
        t.speedRpm = p.getShort() / 10.0f;
        t.mechanicalDeg = p.getInt() / 100.0f;
        t.electricalDeg = (p.getShort() & 0xFFFF) / 100.0f;
        t.target = p.getInt() / 1000.0f;
        t.dutyA = (p.get() & 0xFF) * 100.0f / 255.0f;
        t.dutyB = (p.get() & 0xFF) * 100.0f / 255.0f;
        t.dutyC = (p.get() & 0xFF) * 100.0f / 255.0f;
        t.vbus = (p.get() & 0xFF) / 5.0f;
        t.currentLimit = (p.get() & 0xFF) * 0.05f;
        return t;
    }

    /** CRC16-CCITT-FALSE: poly=0x1021, init=0xFFFF。 */
    public static int crc16(byte[] data, int offset, int length) {
        int crc = 0xFFFF;
        for (int i = offset; i < offset + length; i++) {
            crc ^= (data[i] & 0xFF) << 8;
            for (int bit = 0; bit < 8; bit++) {
                if ((crc & 0x8000) != 0) {
                    crc = ((crc << 1) ^ 0x1021) & 0xFFFF;
                } else {
                    crc = (crc << 1) & 0xFFFF;
                }
            }
        }
        return crc;
    }
}
