package org.iterum.ngage;

import android.os.ParcelFileDescriptor;
import java.io.*;
import java.util.*;
import java.util.concurrent.CountDownLatch;

/** The emulator core. It runs in this app on a thread of its own, so that
 *  Android treats it as part of the app in view, and takes commands over a pipe.
 *  All calls come from one thread. */
final class Core implements Closeable {
    static final class Failure extends IOException {
        final boolean off, refused; // refused: only this command failed, the phone goes on
        Failure(String s, boolean off, boolean refused) { super(s); this.off = off; this.refused = refused; }
    }
    static { System.loadLibrary("iterum"); }
    private static native int run(String[] args, String[] settings, int input, int output, String log);

    private final Thread thread; private volatile int id, code = -1;
    private final OutputStream in;
    private final BufferedInputStream out;
    private final byte[] line = new byte[4096];
    byte[] sound = new byte[0];

    Core(String board, File mcu, File ppm, Map<String, String> settings, File log) throws IOException {
        String[] args = {"iterum", board, mcu.getPath(), ppm.getPath(), "/dev/null", "3500000000000000", "bringup"};
        settings.put("ITERUM_CONTROL", "1"); String[] set = new String[settings.size()]; int i = 0;
        for (Map.Entry<String, String> e : settings.entrySet()) set[i++] = e.getKey() + "=" + e.getValue();
        ParcelFileDescriptor[] to = ParcelFileDescriptor.createPipe(), from = ParcelFileDescriptor.createPipe();
        in = new BufferedOutputStream(new ParcelFileDescriptor.AutoCloseOutputStream(to[1]), 1024);
        out = new BufferedInputStream(new ParcelFileDescriptor.AutoCloseInputStream(from[0]), 1 << 17);
        int a = to[0].detachFd(), b = from[1].detachFd(); CountDownLatch up = new CountDownLatch(1);
        thread = new Thread(null, () -> {
            android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_URGENT_DISPLAY);
            id = android.os.Process.myTid(); up.countDown(); code = run(args, set, a, b, log.getPath());
        }, "core", 64L << 20);
        thread.start();
        try { up.await(); } catch (InterruptedException e) { Thread.currentThread().interrupt(); }
        for (String s : until("READY", null)) { thawed |= s.equals("THAW yes"); if (s.startsWith("THAW no")) DebugLog.note("FASTBOOT " + s.substring(5)); }
    }
    private boolean thawed;
    /** Whether it goes on from a phone frozen earlier. */
    boolean thawed() { return thawed; }
    int threadId() { return id; }
    void send(String command) throws IOException { in.write((command + "\n").getBytes("UTF-8")); }
    void flush() throws IOException { in.flush(); }
    /** Sends one command and waits for its end. */
    List<String> command(String command) throws IOException { send(command); flush(); return until("OK", null); }

    private Failure ended() {
        try { thread.join(2000); } catch (InterruptedException e) { Thread.currentThread().interrupt(); }
        return new Failure("The emulator ended unexpectedly (" + code + ").", false, false);
    }
    private String readLine() throws IOException {
        int n = 0;
        for (int c; (c = out.read()) != '\n'; ) {
            if (c < 0) throw ended();
            if (n < line.length) line[n++] = (byte) c;
        }
        return new String(line, 0, n, "UTF-8");
    }
    private void readFully(byte[] to, int n) throws IOException {
        for (int at = 0; at < n; ) {
            int k = out.read(to, at, n - at);
            if (k < 0) throw ended();
            at += k;
        }
    }
    /** Reads the answer to a command. A picture goes to frame, if there is one. */
    List<String> until(String end, byte[] frame) throws IOException {
        List<String> lines = new ArrayList<>();
        while (true) {
            String s = readLine();
            if (s.startsWith(end + " ")) { lines.add(s); return lines; }
            if (s.startsWith("FRAME ")) readFully(frame, Integer.parseInt(s.substring(6)));
            else if (s.startsWith("PCM ")) { sound = new byte[Integer.parseInt(s.substring(4))]; readFully(sound, sound.length); }
            else if (s.startsWith("POWER OFF")) throw new Failure(s, true, false);
            else if (s.startsWith("ERROR ")) throw new Failure(s.substring(6), false, end.equals("OK"));
            else if (s.startsWith("STRICT STOP") || s.startsWith("LIMIT")) throw new Failure(s, false, false);
            else lines.add(s);
        }
    }
    /** Ends the core. It writes the phone's memory on its way out. */
    @Override public void close() { end("quit"); }
    /** Ends it with nothing written: the phone's memory and its card stay as they were last saved. */
    void drop() { end("drop"); }
    private void end(String how) {
        try { send(how); flush(); } catch (IOException ignored) { }
        try { in.close(); } catch (IOException ignored) { }
        try { byte[] rest = new byte[4096]; while (out.read(rest) >= 0) { } } catch (IOException ignored) { }
        try { thread.join(); } catch (InterruptedException e) { Thread.currentThread().interrupt(); }
        try { out.close(); } catch (IOException ignored) { }
    }
}
