package org.iterum.ngage;

import android.content.SharedPreferences;
import android.os.*;
import java.io.*;
import java.util.concurrent.*;

/** What is on the saved cards. A card's folders are read once, away from the
 *  window's thread, and again only when its file has changed. */
final class Facts {
    interface Told { void now(CardBuilder.Info info); }
    private final SharedPreferences prefs; private final Handler ui = new Handler(Looper.getMainLooper());
    private final ExecutorService worker = Executors.newSingleThreadExecutor(r -> { Thread t = new Thread(r, "cards"); t.setDaemon(true); return t; });
    Facts(SharedPreferences p) { prefs = p; }

    static String stamp(File card) { return card.length() + ":" + card.lastModified(); }
    private static String key(String name) { return "facts:" + name; }
    /** What is known without opening the card, or null. */
    CardBuilder.Info known(File card) {
        String s = prefs.getString(key(card.getName()), ""), stamp = stamp(card) + ":"; if (!s.startsWith(stamp)) return null;
        String[] f = s.substring(stamp.length()).split(":"); CardBuilder.Info i = new CardBuilder.Info();
        try { i.mib = Integer.parseInt(f[0]); i.files = Integer.parseInt(f[1]); } catch (RuntimeException e) { return null; }
        i.ecp = f[2].contains("e"); i.nokia = f[2].contains("n"); i.unreadable = f[2].contains("x"); i.linux = f[2].contains("l"); i.linuxQd = f[2].contains("q"); return i;
    }
    /** Keeps what was found while the card had this stamp. */
    void keep(File card, String stamp, CardBuilder.Info i) {
        prefs.edit().putString(key(card.getName()), stamp + ":" + i.mib + ":" + i.files + ":-" + (i.ecp ? "e" : "") + (i.nokia ? "n" : "") + (i.unreadable ? "x" : "") + (i.linux ? "l" : "") + (i.linuxQd ? "q" : "")).apply();
    }
    /** Reads the card if it has to. Not for the window's thread. */
    CardBuilder.Info read(File card) {
        CardBuilder.Info i = known(card); if (i != null) return i;
        String stamp = stamp(card); long t = System.nanoTime(); boolean keep = true;
        try { i = CardBuilder.inspect(card); }
        catch (CardBuilder.Bad e) { i = new CardBuilder.Info(); i.unreadable = true; }
        catch (IOException e) { i = new CardBuilder.Info(); i.unreadable = true; keep = false; } // perhaps only this time
        if (keep && card.isFile()) keep(card, stamp, i);
        DebugLog.note("LIBRARY read " + card.getName() + ": " + i.files + " files" + (i.ecp ? ", ECP" : "") + (i.nokia ? ", nokia.dat" : "") + (i.linux || i.linuxQd ? ", Linux" : "") + (i.unreadable ? ", unreadable" : "") + ", " + (System.nanoTime() - t) / 1000000 + " ms"); return i;
    }
    /** Tells what is on the card: at once if it is known, else a little later. For the window's thread. */
    void ask(File card, Told told) {
        CardBuilder.Info i = known(card); if (i != null) { told.now(i); return; }
        worker.execute(() -> { android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_BACKGROUND); CardBuilder.Info r = read(card); ui.post(() -> told.now(r)); });
    }
    void move(String old, String name) { String s = prefs.getString(key(old), null); if (s != null) prefs.edit().putString(key(name), s).remove(key(old)).apply(); }
    void forget(String name) { prefs.edit().remove(key(name)).apply(); }
}
