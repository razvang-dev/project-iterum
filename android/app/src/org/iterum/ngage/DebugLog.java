package org.iterum.ngage;

import android.content.Context;
import java.io.*;

/** An optional record for compatibility research: what the memory card is asked,
 *  what the core says about the phone and its firmware, and how fast all of it is.
 *  Off unless its user turns it on. It stays in the app until it is saved from there. */
final class DebugLog {
    static { System.loadLibrary("iterum"); }
    private static final long LIMIT = 8L << 20; // of each of the two files
    private static volatile boolean on;
    private static native void open(String path, long limit);
    private static native void line(String text);

    private static File file(Context c) { return new File(c.getFilesDir(), "debug.txt"); }
    private static File older(Context c) { return new File(c.getFilesDir(), "debug.txt.old"); }
    static boolean on() { return on; }
    static void set(Context c, boolean want) { if (want == on) return; if (!want) { on = false; open(null, 0); return; } open(file(c).getPath(), LIMIT); on = true; }
    static void note(String text) { if (on) for (String s : text.split("\n")) line(s); }
    static long size(Context c) { return file(c).length() + older(c).length(); }
    static void clear(Context c) { boolean was = on; on = false; open(null, 0); file(c).delete(); older(c).delete(); set(c, was); }
    /** The latest part, from the start of a line. */
    static String tail(Context c, int most) {
        String s = end(file(c), most); if (s.length() < most / 2) s = end(older(c), most - s.length()) + s; return s;
    }
    private static String end(File f, int most) {
        try (RandomAccessFile r = new RandomAccessFile(f, "r")) {
            long from = Math.max(0, r.length() - most); byte[] b = new byte[(int) (r.length() - from)]; r.seek(from); r.readFully(b); String s = new String(b, java.nio.charset.StandardCharsets.UTF_8);
            return from == 0 ? s : s.substring(s.indexOf('\n') + 1);
        } catch (IOException e) { return ""; }
    }
    static void save(Context c, OutputStream out) throws IOException {
        for (File f : new File[]{older(c), file(c)}) if (f.isFile()) try (InputStream in = new FileInputStream(f)) { CardBuilder.copy(in, out); }
    }
}
