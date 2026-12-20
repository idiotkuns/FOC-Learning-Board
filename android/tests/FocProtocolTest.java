package com.example.focscope;

import java.io.ByteArrayOutputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

public final class FocProtocolTest {
    private static int checks = 0;

    private static final class Capture implements FocProtocol.Listener {
        final List<FocProtocol.Telemetry> frames = new ArrayList<>();
        final List<String> lines = new ArrayList<>();

        @Override
        public void onTelemetry(FocProtocol.Telemetry telemetry) {
            frames.add(telemetry);
        }

        @Override
        public void onLine(String line) {
            lines.add(line);
        }
    }

    private static void check(boolean condition, String message) {
        checks++;
        if (!condition) {
            throw new AssertionError(message);
        }
    }

    private static void checkNear(float actual, float expected, float tolerance, String message) {
        check(Math.abs(actual - expected) <= tolerance,
                message + " actual=" + actual + " expected=" + expected);
    }

    private static byte[] frame() {
        ByteBuffer p = ByteBuffer.allocate(FocProtocol.PAYLOAD_LEN).order(ByteOrder.LITTLE_ENDIAN);
        p.putShort((short) 1234);
        p.put((byte) FocProtocol.MODE_SPEED);
        p.put((byte) 0x07);
        p.put((byte) 0x02);
        p.put((byte) 7);
        p.put((byte) -1);
        p.put((byte) 0);
        short[] currents = {1250, -2500, 1250, 125, 750, 500, 3300, 5500};
        for (short current : currents) {
            p.putShort(current);
        }
        p.putShort((short) 1230);
        p.putInt(4550);
        p.putShort((short) 31850);
        p.putInt(60000);
        p.put((byte) 128);
        p.put((byte) 64);
        p.put((byte) 192);
        p.put((byte) 60);
        p.put((byte) 40);
        byte[] payload = p.array();

        byte[] f = new byte[FocProtocol.FRAME_LEN];
        f[0] = (byte) FocProtocol.HEADER_0;
        f[1] = (byte) FocProtocol.HEADER_1;
        f[2] = (byte) FocProtocol.TYPE_TELEMETRY;
        f[3] = (byte) FocProtocol.PAYLOAD_LEN;
        System.arraycopy(payload, 0, f, 4, payload.length);
        int crc = FocProtocol.crc16(f, 2, 2 + FocProtocol.PAYLOAD_LEN);
        f[FocProtocol.FRAME_LEN - 2] = (byte) (crc & 0xFF);
        f[FocProtocol.FRAME_LEN - 1] = (byte) ((crc >> 8) & 0xFF);
        return f;
    }

    private static void feedChunks(FocProtocol.Parser parser, byte[] data, int chunk,
                                   FocProtocol.Listener listener) {
        byte[] tmp = new byte[chunk];
        for (int i = 0; i < data.length; i += chunk) {
            int n = Math.min(chunk, data.length - i);
            System.arraycopy(data, i, tmp, 0, n);
            parser.feed(tmp, n, listener);
        }
    }

    private static void feedAll(FocProtocol.Parser parser, byte[] data, FocProtocol.Listener l) {
        parser.feed(data, data.length, l);
    }

    private static void testCrc() {
        byte[] s = "123456789".getBytes(StandardCharsets.US_ASCII);
        check(FocProtocol.crc16(s, 0, s.length) == 0x29B1, "CRC16-CCITT-FALSE vector");
    }

    private static void testSingleFrame() {
        FocProtocol.Parser parser = new FocProtocol.Parser();
        Capture c = new Capture();
        feedAll(parser, frame(), c);
        check(c.frames.size() == 1, "one telemetry frame");
        check(c.lines.isEmpty(), "no text lines");
        FocProtocol.Telemetry t = c.frames.get(0);
        check(t.seq == 1234, "seq");
        check(t.mode == FocProtocol.MODE_SPEED, "mode");
        check(t.flags == 0x07, "flags");
        check(t.calibrated() && t.aligned() && t.encoderValid(), "flag accessors");
        check(t.encoderStatus == 0x02, "encoder status");
        check(t.polePairs == 7, "pole pairs");
        check(t.direction == -1, "direction");
        checkNear(t.ia, 1.25f, 1e-6f, "ia");
        checkNear(t.ib, -2.5f, 1e-6f, "ib");
        checkNear(t.ic, 1.25f, 1e-6f, "ic");
        checkNear(t.id, 0.125f, 1e-6f, "id");
        checkNear(t.iq, 0.75f, 1e-6f, "iq");
        checkNear(t.iqRef, 0.5f, 1e-6f, "iqRef");
        checkNear(t.vd, 3.3f, 1e-6f, "vd");
        checkNear(t.vq, 5.5f, 1e-6f, "vq");
        checkNear(t.speedRpm, 123f, 1e-6f, "speed");
        checkNear(t.mechanicalDeg, 45.5f, 1e-6f, "mechanical");
        checkNear(t.electricalDeg, 318.5f, 1e-6f, "electrical");
        checkNear(t.target, 60f, 1e-6f, "target");
        checkNear(t.dutyA, 128 * 100f / 255f, 1e-4f, "dutyA");
        checkNear(t.dutyB, 64 * 100f / 255f, 1e-4f, "dutyB");
        checkNear(t.dutyC, 192 * 100f / 255f, 1e-4f, "dutyC");
        checkNear(t.vbus, 12f, 1e-6f, "vbus");
        checkNear(t.currentLimit, 2f, 1e-6f, "limit");
    }

    private static byte[] concat(byte[]... parts) {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        for (byte[] part : parts) {
            out.write(part, 0, part.length);
        }
        return out.toByteArray();
    }

    private static byte[] ascii(String s) {
        return s.getBytes(StandardCharsets.US_ASCII);
    }

    private static void testSplitWithText() {
        byte[] data = concat(ascii("OK LED1 ON\r\n"), frame(), ascii("ERR TEST\r\n"), frame());
        for (int chunk : new int[]{1, 2, 3, 5, 17, 46}) {
            FocProtocol.Parser parser = new FocProtocol.Parser();
            Capture c = new Capture();
            feedChunks(parser, data, chunk, c);
            check(c.frames.size() == 2, "chunk " + chunk + " frames");
            check(c.lines.size() == 2, "chunk " + chunk + " lines=" + c.lines);
            check(c.lines.get(0).equals("OK LED1 ON"), "line 0");
            check(c.lines.get(1).equals("ERR TEST"), "line 1");
        }
    }

    private static void testCorruptThenGood() {
        byte[] bad = frame();
        bad[10] ^= 0x40;
        FocProtocol.Parser parser = new FocProtocol.Parser();
        Capture c = new Capture();
        feedAll(parser, concat(bad, frame()), c);
        check(c.frames.size() == 1, "corrupt frame skipped, good frame kept");
        check(c.frames.get(0).seq == 1234, "good frame parsed");
    }

    private static void testGarbagePrefix() {
        FocProtocol.Parser parser = new FocProtocol.Parser();
        Capture c = new Capture();
        byte[] garbage = new byte[]{0x01, 0x02, 0x03, 0x00, (byte) 0xAA, 0x00};
        feedAll(parser, concat(garbage, frame()), c);
        check(c.frames.size() == 1, "garbage prefix skipped");
    }

    private static void testModeNames() {
        check(FocProtocol.modeName(FocProtocol.MODE_STOP).equals("STOP"), "mode stop");
        check(FocProtocol.modeName(FocProtocol.MODE_TORQUE).equals("TORQUE"), "mode torque");
        check(FocProtocol.modeName(FocProtocol.MODE_POS).equals("POS"), "mode pos");
        check(FocProtocol.modeName(99).equals("MODE 99"), "mode unknown");
    }

    public static void main(String[] args) {
        testCrc();
        testSingleFrame();
        testSplitWithText();
        testCorruptThenGood();
        testGarbagePrefix();
        testModeNames();
        System.out.println("FocProtocolTest: " + checks + " checks passed");
    }
}
