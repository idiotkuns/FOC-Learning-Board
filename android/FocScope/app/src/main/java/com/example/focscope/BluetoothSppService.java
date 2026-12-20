package com.example.focscope;

import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothSocket;

import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.UUID;
import java.util.concurrent.LinkedBlockingQueue;
import java.util.concurrent.TimeUnit;

/** 经典蓝牙 SPP 连接：只连接系统里已经配对的设备，不主动扫描。 */
public final class BluetoothSppService {

    public static final UUID SPP_UUID =
            UUID.fromString("00001101-0000-1000-8000-00805F9B34FB");

    public interface Listener {
        void onConnected(String name);

        void onDisconnected(String reason);

        void onTelemetry(FocProtocol.Telemetry telemetry);

        void onLine(String line);
    }

    private final BluetoothAdapter adapter;
    private final Object lock = new Object();
    private final LinkedBlockingQueue<byte[]> txQueue = new LinkedBlockingQueue<>();
    private int generation = 0;
    private BluetoothSocket socket;
    private volatile boolean connected = false;
    private volatile Listener activeListener;

    public BluetoothSppService(BluetoothAdapter adapter) {
        this.adapter = adapter;
    }

    public boolean isConnected() {
        return connected;
    }

    public void connect(BluetoothDevice device, final Listener listener) {
        disconnect();
        activeListener = listener;
        final int myGen;
        synchronized (lock) {
            myGen = ++generation;
        }
        txQueue.clear();
        final BluetoothDevice target = device;
        Thread t = new Thread(new Runnable() {
            @Override
            public void run() {
                doConnect(myGen, target, listener);
            }
        }, "foc-connect");
        t.start();
    }

    private void doConnect(int myGen, BluetoothDevice device, Listener listener) {
        BluetoothSocket s = null;
        String reason = "连接已结束";
        try {
            s = device.createRfcommSocketToServiceRecord(SPP_UUID);
            synchronized (lock) {
                if (myGen != generation) {
                    closeQuietly(s);
                    return;
                }
                socket = s;
            }
            s.connect();
            synchronized (lock) {
                if (myGen != generation) {
                    return;
                }
            }
            final InputStream in = s.getInputStream();
            final OutputStream out = s.getOutputStream();
            synchronized (lock) {
                if (myGen != generation) {
                    return;
                }
                connected = true;
            }

            String name = null;
            String addr = null;
            try {
                name = device.getName();
            } catch (SecurityException ignored) {
            }
            try {
                addr = device.getAddress();
            } catch (SecurityException ignored) {
            }
            if (name == null || name.length() == 0) {
                name = (addr == null || addr.length() == 0) ? "未知设备" : addr;
            }
            listener.onConnected(name);

            Thread writer = new Thread(new Runnable() {
                @Override
                public void run() {
                    writerLoop(myGen, out);
                }
            }, "foc-writer");
            writer.start();

            reason = readerLoop(myGen, in, listener);
        } catch (Exception e) {
            String msg = e.getMessage();
            reason = "连接/通信异常: " + e.getClass().getSimpleName()
                    + ((msg == null || msg.length() == 0) ? "" : " " + msg);
        } finally {
            boolean notify = false;
            synchronized (lock) {
                if (myGen == generation) {
                    connected = false;
                    if (socket == s) {
                        socket = null;
                    }
                    notify = true;
                }
            }
            closeQuietly(s);
            if (notify) {
                listener.onDisconnected(reason);
            }
        }
    }

    private String readerLoop(int myGen, InputStream in, Listener listener) {
        FocProtocol.Parser parser = new FocProtocol.Parser();
        byte[] buf = new byte[256];
        while (true) {
            synchronized (lock) {
                if (myGen != generation || !connected) {
                    return "连接已结束";
                }
            }
            int n;
            try {
                n = in.read(buf);
            } catch (IOException e) {
                return "读取失败: " + e.getMessage();
            }
            if (n < 0) {
                return "对端关闭连接";
            }
            if (n == 0) {
                continue;
            }
            parser.feed(buf, n, new FocProtocol.Listener() {
                @Override
                public void onTelemetry(FocProtocol.Telemetry telemetry) {
                    boolean valid;
                    synchronized (lock) {
                        valid = (myGen == generation) && connected;
                    }
                    if (valid) {
                        listener.onTelemetry(telemetry);
                    }
                }

                @Override
                public void onLine(String line) {
                    boolean valid;
                    synchronized (lock) {
                        valid = (myGen == generation) && connected;
                    }
                    if (valid) {
                        listener.onLine(line);
                    }
                }
            });
        }
    }

    private void writerLoop(int myGen, OutputStream out) {
        while (true) {
            synchronized (lock) {
                if (myGen != generation || !connected) {
                    return;
                }
            }
            byte[] data;
            try {
                data = txQueue.poll(100, TimeUnit.MILLISECONDS);
            } catch (InterruptedException e) {
                return;
            }
            if (data == null) {
                continue;
            }
            synchronized (lock) {
                if (myGen != generation || !connected) {
                    return;
                }
            }
            try {
                out.write(data);
                out.flush();
            } catch (IOException e) {
                BluetoothSocket s;
                synchronized (lock) {
                    s = socket;
                }
                closeQuietly(s);
                return;
            }
        }
    }

    public boolean sendCommand(String command) {
        if (command == null) {
            return false;
        }
        String text = command.endsWith("\n") ? command : command + "\r\n";
        return sendBytes(text.getBytes(StandardCharsets.US_ASCII));
    }

    public boolean sendBytes(byte[] data) {
        if (data == null) {
            return false;
        }
        synchronized (lock) {
            if (!connected) {
                return false;
            }
        }
        return txQueue.offer(data);
    }

    /** 给固件发送停止和关闭遥测命令，稍后断开，适合用户主动断开场景。 */
    public void disconnectGracefully() {
        final int myGen;
        final Listener listener = activeListener;
        synchronized (lock) {
            if (!connected) {
                return;
            }
            myGen = generation;
        }
        sendCommand("FOC STOP");
        sendCommand("FOC STREAM 0");
        Thread t = new Thread(new Runnable() {
            @Override
            public void run() {
                try {
                    Thread.sleep(300);
                } catch (InterruptedException ignored) {
                }
                if (disconnectIfGeneration(myGen) && listener != null) {
                    listener.onDisconnected("已断开");
                }
            }
        }, "foc-disconnect");
        t.start();
    }

    private boolean disconnectIfGeneration(int gen) {
        BluetoothSocket s;
        synchronized (lock) {
            if (gen != generation) {
                return false;
            }
            generation++;
            connected = false;
            s = socket;
            socket = null;
        }
        closeQuietly(s);
        txQueue.clear();
        return true;
    }

    public void disconnect() {
        BluetoothSocket s;
        synchronized (lock) {
            generation++;
            connected = false;
            s = socket;
            socket = null;
        }
        closeQuietly(s);
        txQueue.clear();
    }

    private static void closeQuietly(BluetoothSocket s) {
        if (s != null) {
            try {
                s.close();
            } catch (IOException ignored) {
            }
        }
    }
}
