package org.iterum.ngage;

import android.content.*;
import android.os.*;
import java.io.*;
import java.security.MessageDigest;
import java.util.*;

/** The emulated phone: its files, its core and the thread that keeps it in step
 *  with the clock. */
final class Phone {
    interface Screen { void frame(byte[] pixels); void status(String text, boolean off); void veil(boolean on); void speed(int percent, double fps);
        /** Game Mode: a game has begun, or with none on, why (null: it was left). */ void playing(boolean on, String problem); }
    interface Done { void now(String problem); }
    static final long SECOND = 104000000L, SLICE = SECOND / 60, EARLY = 10 * SECOND, HOME = 30 * SECOND; // from when on the phone takes a card, and opens its menus
    private static final long TIME = 1000000000L / 60;
    final Keys keys = new Keys();
    /** How fast this device could run the phone, in percent of the real one. */
    volatile int reach;
    /** No sound during a call. Everything else on this device plays on beside the phone, such as music. */
    private boolean quiet; private long asked;
    private boolean calling() {
        long now = System.nanoTime(); if (now - asked < SECOND_NS && asked != 0) return quiet; asked = now;
        int mode = context.getSystemService(android.media.AudioManager.class).getMode(); return quiet = mode == android.media.AudioManager.MODE_IN_CALL || mode == android.media.AudioManager.MODE_IN_COMMUNICATION || mode == android.media.AudioManager.MODE_RINGTONE;
    }
    private static final long SECOND_NS = 1000000000L;
    private final Context context; private final SharedPreferences prefs;
    /** Android may discard the app's window and make a new one, for instance while
     *  a file is being chosen. The phone goes on, and is shown in the next one. */
    private static final Screen NONE = new Screen() {
        @Override public void frame(byte[] pixels) { } @Override public void status(String text, boolean off) { } @Override public void veil(boolean on) { } @Override public void speed(int percent, double fps) { } @Override public void playing(boolean on, String problem) { } };
    private volatile Screen screen = NONE; private volatile String said; private volatile boolean off, veiled;
    void attach(Screen s) { screen = s == null ? NONE : s; any = false; screen.status(said, off); screen.veil(veiled); }
    /** Whether it has switched itself off or stopped with an error. */
    boolean off() { return off; }
    private void say(String text, boolean end) { said = text; off = end; screen.status(text, end); }
    private void veil(boolean on) { veiled = on; screen.veil(on); }
    private final Object lock = new Object();
    private Thread thread; private boolean wanted, saveNow, stopping, again; private volatile boolean running;
    private final ArrayDeque<String> extra = new ArrayDeque<>();
    private String cardWanted; private Done cardDone; // a card to put in, or "" for none
    private String codeWanted; private Done codeDone; // a code to dial
    // Of the phone's thread:
    private Core core; private long ticks; private final byte[] frame = new byte[176 * 208 * 2], shown = new byte[frame.length]; private volatile boolean any;
    private Done waiting; private String waitingFor; // a card whose ID is being found

    /** What is on the saved cards. */
    final Facts facts;
    Phone(Context c, SharedPreferences p) { context = c; prefs = p; facts = new Facts(p); }

    // --- the debug log
    /** It has been turned on or off. */
    void traced() { if (alive()) later("trace mmc " + (DebugLog.on() ? "on" : "off")); describe(); }
    /** What all that follows was recorded with. */
    void describe() {
        if (!DebugLog.on()) return; Model m = Model.of(prefs); String version = "";
        try { version = context.getPackageManager().getPackageInfo(context.getPackageName(), 0).versionName; } catch (android.content.pm.PackageManager.NameNotFoundException ignored) { }
        DebugLog.note("ITERUM v" + version + " for Android, " + new java.text.SimpleDateFormat("yyyy-MM-dd HH:mm:ss Z", Locale.ROOT).format(new Date())
            + "\nDEVICE " + Build.MANUFACTURER + " " + Build.MODEL + ", " + (Build.VERSION.SDK_INT >= 31 ? Build.SOC_MODEL : Build.HARDWARE) + ", Android " + Build.VERSION.RELEASE + ", " + Runtime.getRuntime().availableProcessors() + " cores"
            + "\nFIRMWARE " + m.name + ", " + m.version + ", MCU " + m.mcu + ", PPM " + m.ppm + (m.audio == null ? "" : ", audio DSP " + m.audio)
            + "\nSETTINGS " + (gameMode() ? "Game Mode" : "whole phone") + ", CPU x" + prefs.getInt("cpu", 1) + ", memory " + prefs.getInt("ram", 16) + " MB, battery " + battery() + ", network " + (prefs.getString("network", "").isEmpty() ? "home" : prefs.getString("network", "")) + ", sound " + (prefs.getBoolean("sound", true) ? "on" : "off"));
    }
    private void describe(File card) {
        if (!DebugLog.on()) return; if (DebugLog.size(context) == 0) describe(); // it has been cleared
        CardBuilder.Info i = facts.read(card);
        DebugLog.note("CARD " + card.getName() + ", " + card.length() / 1048576 + " MB, " + (i.unreadable ? "unreadable" : i.linux || i.linuxQd ? "Linux" : i.ecp ? "ECP game" : i.nokia ? "non-ECP game" : "ordinary card") + ", " + i.files + " files, " + (writable(card.getName()) ? "R/W" : "R/O"));
    }
    /** Phone time, pictures, blocks read from and written to the card, and phone time its processor was idle. */
    private long[] counters() throws IOException { return counters(core.command("stats")); }
    private static long[] counters(List<String> answer) { String[] s = answer.get(0).split(" "); return new long[]{Long.parseLong(s[1]), Long.parseLong(s[2]), Long.parseLong(s[4]), Long.parseLong(s[5]), Long.parseLong(s[6])}; }
    /** What happened between two of these. */
    private static String between(long[] a, long[] b, double seconds) {
        double t = Math.max(1, b[0] - a[0]);
        return String.format(Locale.ROOT, "%.1f s of phone time in %.1f s, speed %.0f%%, %.1f FPS, phone CPU %.0f%% busy, card read %d KB, written %d KB", t / SECOND, seconds, t * 100 / SECOND / seconds, (b[1] - a[1]) / seconds, 100 - (b[4] - a[4]) * 100 / t, (b[2] - a[2]) / 2, (b[3] - a[3]) / 2);
    }
    private long[] mark; private long markAt, longest; private int slices, slow; // since the last line about performance
    private void performance(double load) throws IOException {
        long[] now = counters(); long t = System.nanoTime();
        if (mark != null) DebugLog.note("PERF " + between(mark, now, (t - markAt) / 1e9) + String.format(Locale.ROOT, ", a slice of 16.7 ms takes %.1f ms, longest %.1f ms, %d of %d late", load * 16.7, longest / 1e6, slow, slices));
        mark = now; markAt = t; longest = 0; slices = slow = 0;
    }

    File state() { return new File(context.getFilesDir(), "phone"); }
    /** A new phone at the next start. This one may not be running. */
    void renew() { Model m = Model.of(prefs); wipe(new File(state(), m.board)); if (m == Model.QD) clean().delete(); prefs.edit().putBoolean(m.seeded(), false).commit(); }
    private static void wipe(File f) { File[] all = f.listFiles(); if (all != null) for (File x : all) wipe(x); f.delete(); }
    File cards() { File f = new File(context.getFilesDir(), "cards"); f.mkdirs(); return f; }
    private File cardNamed(String n) { File f = new File(cards(), n); return n.isEmpty() || !f.isFile() ? null : f; }
    File card() { return cardNamed(prefs.getString("card", "")); }
    boolean alive() { return thread != null && thread.isAlive(); }

    void resume() {
        synchronized (lock) { running = true; if (stopping) { again = true; return; } wanted = true; lock.notifyAll(); }
        if (!alive()) { thread = new Thread(this::life, "phone"); thread.start(); }
    }
    /** Stands still while the app is not in view; the phone's memory is written. */
    void pause() { synchronized (lock) { running = again = false; saveNow = true; keys.reset(); extra.add("release-all"); lock.notifyAll(); } }
    void later(String command) { synchronized (lock) { extra.add(command); lock.notifyAll(); } }
    /** Puts a card into the phone, or with "" takes it out, as it runs. The answer is null when done. */
    void swap(String name, Done done) {
        if (!alive()) { prefs.edit().putString("card", name).commit(); done.now(null); return; }
        synchronized (lock) { cardWanted = name; cardDone = done; lock.notifyAll(); }
    }
    /** Dials one of the phone's reset codes on its home screen. The phone then asks
     *  whether to go on, and for its lock code. The answer is null when it has asked. */
    void dial(String code, Done done) { synchronized (lock) { codeWanted = code; codeDone = done; lock.notifyAll(); } }
    // --- Game Mode, powered by FastBoot: games only, straight from a list. The phone
    // is woken as it was once it had started, out of sight, with no card in it. It is
    // the same phone as outside this mode: used there, it has to start once more, as
    // the core takes a kept phone only if nothing has been written to its flash since.
    boolean gameMode() { return prefs.getBoolean("game", true) && Model.of(prefs).swaps; }
    private String gameWanted; private boolean leaveWanted; private volatile boolean playing;
    private final CardExport cardExport = new CardExport();
    /** Only an export of the same card waits for its held image to be committed. */
    FileInputStream openCardForExport(String name) throws IOException { return cardExport.open(cards(), name, 120000); }
    /** Read-only, as games left the factory, unless its user chose otherwise. */
    boolean writable(String name) { return prefs.getBoolean("rw:" + name, false); }
    /** Whether a game is on. */
    boolean playing() { return playing; }
    void play(String name) { synchronized (lock) { gameWanted = name; leaveWanted = false; lock.notifyAll(); } resume(); }
    void leave() { synchronized (lock) { leaveWanted = true; lock.notifyAll(); } resume(); }
    private boolean stopped() { synchronized (lock) { return !wanted || leaveWanted; } }
    private File clean() { return new File(context.getFilesDir(), "clean.phone"); }
    /** Whether Nokia's own interface is on the screen: its antenna symbol, plain or
     *  faded behind a note, is there in every menu and in no game. */
    private boolean faded() { return sees(0, 29, 11, 14, "2cd2c8fd33fad228f193262ed2ad02742039af0f33ab0366218484f53b894722"); }
    private boolean plain() { return sees(0, 29, 11, 14, "ce5660ad4f8a0794c7444cc05e9ce2d037bfe42638b0116ac9edc436cc8a11f1"); }
    /** The pattern beside an application's title. The antenna can go before it. */
    private boolean bar() { return sees(70, 30, 90, 8, "4fb7bb078d5c9c0e9f3e2f270200e115b2c233186200213a335fd575b0abdb78"); }
    /** The same behind a note. */
    private boolean barred() { return bar() || sees(70, 30, 90, 8, "0dc9604813380fb44b32565adaac6226b3944f1699bc126a7c5dea8c39e157b4"); }
    /** The phone's own home screen or main menu, and no longer something from the card. An application can
     *  keep Nokia's title bar, as a home-made one may do; those two are known by more than that. */
    private boolean outside() { return arriving() || icons() || sees(57, 4, 34, 18, "c6593c7cc1056f397f9e71b7d02ae1d0896ef89fe93ed1b9b9d6c821211602d6") || nokia() && !barred(); }
    private boolean flat(int x, int y, int w, int h) {
        for (int r = y; r < y + h; r++) for (int c = x; c < x + w; c++) { int i = 2 * (r * 176 + c), j = 2 * (y * 176 + x); if (frame[i] != frame[j] || frame[i + 1] != frame[j + 1]) return false; }
        return true;
    }
    /** An application with a title bar that has nothing below it yet. */
    private boolean empty() { return flat(0, 48, 176, 138); }
    private boolean nokia() { return plain() || faded(); }
    private boolean wallpaper() { return sees(16, 112, 80, 20, "664a5d287f5deb63b5eae5f0a114293141d00203dfbb5735181c58d7028bcfdc"); }
    /** The first bits of the home screen to be drawn when a game ends: its background or its battery symbol. */
    private boolean arriving() { return wallpaper() || sees(165, 31, 10, 12, "457ecb4fecd625b3804cac30568a5284815680efceb296041f22e033b56c2b51"); }
    private boolean blank() { for (int i = 2; i < frame.length; i += 2) if (frame[i] != frame[0] || frame[i + 1] != frame[1]) return false; return true; }
    /** "Applications on memory card can be opened from 'Menu'": not a card that starts by itself. */
    private boolean note() { return sees(7, 96, 98, 64, "ac1df241bad7e663f0197f44793663d0aa5203421d5334d2b35c9ea25421fe3a"); }
    private void keep() throws IOException {
        try { core.command("freeze " + clean().getPath()); } catch (Core.Failure e) { if (!e.refused) throw e; } // the next start takes longer
    }
    /** Runs the phone out of sight until its home screen has been there for a while. */
    private boolean home(int seconds, boolean always) throws IOException {
        int still = 0, over = 0;
        for (int i = 0; i < seconds * 4 && (always || !(renewing ? asked() : gone())); i++) {
            pass(SECOND / 4); still = plain() ? still + 1 : 0; if (still >= 4) return true;
            over = nokia() ? 0 : over + 1; if (faded() && i % 16 == 15 || over >= 24 && i % 12 == 11) key("lsk", 0); // a note, or the questions of a first start
        }
        return false;
    }
    private int barFor = -1;
    private boolean renewing, used;
    private boolean asked() { synchronized (lock) { return !wanted || gameWanted != null || leaveWanted || cardWanted != null || codeWanted != null; } }
    // --- Linux for the N-Gage (github.com/ngagesdk/ngage-emu, device/nglinux) on a card in the list of games.
    // It starts only while a phone is being switched on, so it gets phones of its own, apart from the user's: a
    // first N-Gage, or a QD if its user chose so or the card has nothing else. Such a phone is kept as it is once Symbian
    // has read Linux from the card and before Linux notes the time. A start changes the card, so the next one is
    // prepared after each.
    private volatile Model linux;
    /** The phone that is on in place of the one of the settings, in Game Mode, whole and with all of its keys. */
    Model whole() { return linux; }
    private File linuxHome(Model m) { return new File(context.getFilesDir(), "linux-" + m.board); }
    private File linuxKept(Model m) { return new File(linuxHome(m), "linux.phone"); }
    /** The phone for a card with Linux, or null for any other card. The first N-Gage has more: telephone, messages and sound. */
    Model linuxOn(String name, CardBuilder.Info i) { return i.linux && !(i.linuxQd && prefs.getBoolean("qd:" + name, false)) ? Model.CLASSIC : i.linuxQd ? Model.QD : null; }
    private Core linuxCore(Model m, File card, boolean kept) throws IOException {
        File firmware = new File(context.getFilesDir(), "firmware"), mcu = new File(firmware, m.mcu), ppm = new File(firmware, m.ppm);
        asset(m.mcu, mcu); asset(m.ppm, ppm); if (m.audio != null) asset(m.audio, new File(firmware, m.audio)); kept &= linuxKept(m).isFile();
        if (!kept) { wipe(linuxHome(m)); for (String n : context.getAssets().list(m.seed)) if (!n.endsWith(".phone")) asset(m.seed + "/" + n, new File(linuxHome(m), m.memory + "/" + n)); }
        clear(linuxHome(m)); clear(cards()); Map<String, String> s = new HashMap<>();
        s.put("ITERUM_STATE_DIR", linuxHome(m).getPath()); s.put("ITERUM_SYNC_PC_CLOCK", "1"); s.put("ITERUM_OC", String.valueOf(prefs.getInt("cpu", 1))); s.put("ITERUM_RAM", "16"); s.put("ITERUM_CARD_RECOVERY", "0");
        if (m.audio != null) s.put("ITERUM_ADSP_FIRMWARE", new File(firmware, m.audio).getPath());
        s.put("ITERUM_BATTERY", "charge 100 load auto charger off"); s.put("ITERUM_CARD", card.getPath()); s.put("ITERUM_CARD_MODE", writable(card.getName()) ? "rw" : "ro");
        if (kept) s.put("ITERUM_THAW", linuxKept(m).getPath()); if (DebugLog.on()) s.put("ITERUM_TRACE_MMC", "1");
        return new Core(m.board, mcu, ppm, s, new File(context.getFilesDir(), "log.txt"));
    }
    private boolean dark() { int n = 0; for (int i = 1; i < frame.length; i += 2) n += frame[i - 1] & 15; return n < frame.length / 2 * 5; }
    /** The user's phone waits as it was last kept; one with Linux takes its place. Null once Linux is to be seen. */
    private String beginLinux(File card, Model m) throws IOException {
        core.drop(); core = null; hidden = true; linux = m; ticks = 0; if (gone()) return "";
        core = linuxCore(m, card, true); boolean kept = core.thawed(); linuxKept(m).delete(); // it fits only once
        DebugLog.note((kept ? "FASTBOOT the phone with Linux was restored, " : "FASTBOOT Linux starts from reset, ") + m.name);
        if (kept) try { core.command("clock"); } catch (Core.Failure e) { if (!e.refused) throw e; }
        prefs.edit().putString("card", card.getName()).commit();
        while (!stopped()) { pass(SECOND / 4); if (!blank() && dark()) return null; if (ticks > 60 * SECOND) return "Linux did not start from this card."; }
        return "";
    }
    /** Runs until Linux, 1.7 MB, has been read from the card and that has been quiet for a while. Two seconds later Linux would note the time. */
    private boolean loaded(File card) throws IOException {
        long[] was = null; int still = 0;
        while (ticks < 40 * SECOND && !asked() && card.isFile()) {
            pass(SECOND / 4); long[] c = counters(); still = was != null && c[2] > 3000 && c[2] == was[2] && c[3] == was[3] ? still + 1 : 0; was = c; if (still >= 3) return true;
        }
        return false;
    }
    /** Switches that phone off, takes the card out and puts the user's phone back. Before, behind the list, the next start is prepared, unless somebody is quicker. */
    private void finishLinux() throws IOException {
        File card = card(); Model m = linux; core.close(); core = null; prefs.edit().putString("card", "").commit();
        if (card != null && !asked()) {
            ticks = 0; core = linuxCore(m, card, false);
            if (loaded(card)) try { core.command("freeze " + linuxKept(m).getPath()); DebugLog.note("FASTBOOT the next start of Linux is ready"); } catch (Core.Failure e) { if (!e.refused) throw e; }
            core.drop(); core = null;
        }
        linux = null; cardExport.released(); if (!gone()) again();
    }
    private void again() throws IOException { clear(state()); clear(cards()); core = start.core(); boolean thawed = core.thawed(); ticks = thawed ? HOME : 0; settle(thawed); }

    private interface Start { Core core() throws IOException; }
    private Start start;
    /** Forgets all that happened since the phone was last kept, and goes on from there. A game that is cut
     *  short while it loads can leave Nokia's sound server broken for all that come after it. */
    private void back() throws IOException {
        hidden = true; keys.reset(); if (core != null) core.drop(); core = null; linux = null; cardExport.released(); prefs.edit().putString("card", "").commit(); if (gone()) return;
        again();
    }
    /** Switches the phone off and on behind the list of games, so that the next one finds nothing left of the
     *  last. If somebody is quicker, the phone as it was before does. */
    private void renewed() throws IOException {
        hidden = true; renewing = true;
        try {
            core.command("restart sync"); ticks = 0; while (ticks < HOME - 5 * SECOND && !asked()) pass(SECOND / 4);
            if (!asked() && home(60, false)) { keep(); return; }
        } finally { renewing = false; }
        back();
    }
    private boolean gone() { synchronized (lock) { return !wanted; } }
    private void settle(boolean thawed) throws IOException {
        hidden = true; if (thawed) return;
        say("Getting the phone ready...", false); while (ticks < HOME - 5 * SECOND && !gone()) pass(SECOND / 2);
        if (home(60, false)) { keep(); DebugLog.note("FASTBOOT the phone is up and was kept"); } say(null, false);
    }
    /** Card in, and the phone opens its game by itself. Null once the game is to be seen, else why not. */
    private String begin(String name) throws IOException, InterruptedException {
        File f = cardNamed(name); if (f == null) return "This game is no longer in the app.";
        if (unknown(f)) {
            say("Calculating the card's ID...", false); core.command("card prepare " + f.getPath());
            while (core.command("card prepared").get(0).split(" ")[1].equals("busy")) { if (stopped()) return ""; Thread.sleep(100); }
        }
        say("Starting " + name.replaceFirst("\\.img$", "") + "...", false); Model other = linuxOn(name, facts.read(f)); if (other != null) return beginLinux(f, other);
        try { core.command("clock"); } catch (Core.Failure e) { if (!e.refused) throw e; core.command("restart sync"); ticks = 0; settle(false); } // this device's clock was set back
        key("end", SECOND / 2); // a clock that jumps brings up the screen saver
        core.command("card set ITERUM_CARD_MODE " + (writable(name) ? "rw" : "ro")); core.command("card set ITERUM_CARD_RECOVERY 0"); core.command("card open " + f.getPath());
        prefs.edit().putString("card", name).putBoolean("ready:" + name, true).commit();
        long since = ticks; boolean opened = false; int seen = 0, titled = 0;
        while (!stopped()) {
            pass(SECOND / 4); boolean out = outside(), bar = !out && barred();
            titled = bar && plain() && !empty() ? titled + 1 : 0; if (titled >= 2) return null;
            if (out || bar || nokia()) seen = 0; else if (!blank() && ++seen >= 2) return null;
            boolean in = inserted(); // the phone opens nothing by itself from a writable card
            if (!opened && (in || note() || wallpaper() && ticks - since > 20 * SECOND)) { // its application is the last one in the phone's menu
                opened = true; if (in) key("end", SECOND / 2); else for (int i = 0; i < 32 && faded(); i++) pass(SECOND / 4);
                key("menu", SECOND / 2); await(this::icons, 10); if (icons() && !await(() -> !flat(120, 140, 48, 28), 4)) return "There is no game on this card."; for (int i = 0; i < 9; i++) key("down", SECOND / 8); for (int i = 0; i < 3; i++) key("right", SECOND / 8); key("select", SECOND); since = ticks;
            }
            // One that is new to the phone may prepare its files first, for long, with only its title to be seen.
            if (ticks - since > (wallpaper() || opened && (faded() || icons()) ? 40 : 150) * SECOND) return "This card did not start a game.";
        }
        return "";
    }
    /** The game is closed the way a phone does it when its card is pulled out, and the clean phone is kept for the next one. */
    private void finish() throws IOException {
        hidden = true; keys.reset(); for (String k : KeypadView.NAMES) core.command("release " + k);
        if (linux != null) { finishLinux(); return; }
        if (cardStatus()[2].equals("1")) { try { remove(); } catch (Core.Failure e) { if (!e.refused) throw e; } core.command("card close"); cardExport.released(); pass(SECOND * 3 / 2); }
        prefs.edit().putString("card", "").commit(); key("end", SECOND);
        if (home(20, true)) keep(); else if (!gone()) { core.command("restart sync"); ticks = 0; settle(false); }
        if (!gone()) cardExport.released(); // already-ejected card; ordinary cleanup is complete
    }
    /** Switches off as a pulled battery would, with everything saved. */
    void stop() {
        Thread t = thread; if (t == null) return;
        synchronized (lock) { wanted = false; stopping = true; lock.notifyAll(); }
        try { t.join(20000); } catch (InterruptedException e) { Thread.currentThread().interrupt(); }
        boolean on; synchronized (lock) { thread = null; stopping = false; on = again; again = false; }
        if (on) resume(); // someone came back meanwhile
    }

    private void asset(String name, File to) throws IOException {
        if (to.isFile() && to.length() > 0) return;
        to.getParentFile().mkdirs(); File temp = new File(to.getPath() + ".part");
        try (InputStream in = context.getAssets().open(name)) { CardBuilder.copy(in, temp); }
        if (!temp.renameTo(to)) throw new IOException("cannot write " + to.getName());
    }
    /** What a core leaves behind when Android ends the app under it. */
    private void clear(File dir) {
        File[] all = dir.listFiles(); if (all == null) return;
        for (File f : all) {
            if (f.getName().endsWith(".lock") || f.getName().endsWith(".tmp")) f.delete();
            else if (f.isDirectory()) clear(f);
        }
    }

    /** Lets the phone run for a while as part of something longer. */
    private void pass(long time) throws IOException {
        for (long left = time; left > 0; left -= SLICE) {
            core.send("run " + Math.min(left, SLICE)); core.send("frame"); core.flush();
            core.until("OK", null); core.until("OK", frame); ticks += Math.min(left, SLICE); show();
        }
    }
    private boolean hidden;
    private void show() { if (hidden) return; if (!any || !Arrays.equals(frame, shown)) { any = true; screen.frame(frame); System.arraycopy(frame, 0, shown, 0, frame.length); } }
    private void key(String name, long after) throws IOException { core.command("hold " + name); pass(Keys.HOLD); core.command("release " + name); pass(after); }
    /** Whether a stretch of text on the phone's screen is the one with this fingerprint. */
    private boolean sees(int x, int y, int w, int h, String print) {
        byte[] b = new byte[w * h * 3]; int n = 0;
        for (int r = y; r < y + h; r++) for (int c = x; c < x + w; c++) {
            int i = 2 * (r * 176 + c), lo = frame[i] & 255, hi = frame[i + 1] & 15; b[n++] = (byte) (hi * 17); b[n++] = (byte) ((lo >> 4) * 17); b[n++] = (byte) ((lo & 15) * 17);
        }
        try { StringBuilder s = new StringBuilder(); for (byte v : MessageDigest.getInstance("SHA-256").digest(b)) s.append(Character.forDigit(v >> 4 & 15, 16)).append(Character.forDigit(v & 15, 16)); return s.toString().equals(print); }
        catch (java.security.NoSuchAlgorithmException e) { return false; }
    }
    private boolean menu() { return sees(6, 61, 153, 17, "d222065d8e708ead17a8ba0080758534657cfca0fc1b7adde161dfdaffc18ea4"); }
    /** The first icon of the phone's main menu, which is drawn a while after its title. */
    private boolean icons() { return sees(8, 50, 48, 20, "2b1a39445db5d7f81077fb2e533f0281fb8a9da468ce674d8e52033e0f6f8f11"); }
    private boolean safe() { return sees(7, 120, 125, 52, "30dcba2ae0bb0bacab318e59bc1a47f78acac5279033574703b6b1ab5b872a1b"); }
    /** The card as the phone sees it: fitted, inserted, powered, detached, write protected. */
    private String[] cardStatus() throws IOException { return core.command("card status").get(0).split(" "); }
    /** "Restore all original device settings?", the same on both phones. */
    private boolean asks() { return sees(8, 96, 100, 74, "69c27fa955eec7bf8012adb15e7e75a692814c6bf64b62574ba6426508357ca6"); }
    /** How bright the top of the phone's screen is. The phone fades it behind a question, in any language. */
    private int top() { int n = 0; for (int i = 0; i < 2 * 176 * 13; i += 2) n += (frame[i] & 15) + (frame[i] >> 4 & 15) + (frame[i + 1] & 15); return n * 17 / (3 * 176 * 13); }
    private void type(String code) throws IOException {
        for (int wait = 3; wait < 25; wait *= 2) { // a game that is loading takes its time to close
            key("end", wait * SECOND); int before = 0;
            for (int i = 0; i < code.length(); i++) { char c = code.charAt(i); before = top(); key(c == '*' ? "star" : c == '#' ? "hash" : String.valueOf(c), SECOND / 4); }
            int home = before; if (await(() -> asks() || top() > home + 8, 4)) return;
        }
        key("end", SECOND); throw new Core.Failure("The phone did not ask to reset. Finish what is open on it, go to its home screen and try again.", false, true);
    }
    private boolean cancel() { return sees(116, 190, 60, 18, "3ca134c458abac82466fe95bf5974a2127b883b665342cf88cbd4425effd8aa2"); }
    /** The phone's note about a writable card that has just come in. */
    private boolean inserted() { return sees(7, 96, 100, 60, "b0e84c2d1b3158f6525d9dd8dee0804fbd792a32b23d5cfe54a1470ef8a88d73"); }
    private interface Sight { boolean seen(); }
    private boolean await(Sight s, int seconds) throws IOException { for (int i = 0; i < seconds * 4 && !s.seen(); i++) pass(SECOND / 4); return s.seen(); }
    /** Gets the phone to let go of its card. One that is read-only can simply be
     *  pulled: the phone closes its game and says nothing. With a writable one it
     *  has writing to finish, so this chooses Remove mem. card in the phone's menu,
     *  which can take seconds to open while a game is loading. */
    private void remove() throws IOException {
        String[] s = cardStatus(); if (s[3].equals("0") || s[5].equals("1")) return;
        pass(SLICE); if (safe()) return;
        if (!menu()) key("power", 0);
        if (await(this::menu, 20)) { key("lsk", 0); if (await(this::safe, 20)) return; }
        if (cancel()) key("rsk", SECOND);
        throw new Core.Failure("The phone is still using this MMC, so it was left in.\n\nClose the game first. Then press Power, choose \"Remove mem. card\", and try again in Settings.", false, true);
    }
    /** Whether the original ID of a card is still to be found. The phone compares it
     *  with the card's nokia.dat, and it can take a while. */
    private boolean unknown(File card) {
        if (!prefs.getBoolean("ready:" + card.getName(), false)) return true;
        if (new File(card.getPath() + ".iterum-recovered-cid").exists()) return false;
        CardBuilder.Info i = facts.read(card); return i.unreadable || i.nokia && !i.ecp; // its ID is gone: worked out again
    }
    /** Whether the phone is far enough into its start for a change. Only a writable
     *  card in the slot needs all of it, for the menu it is removed with. */
    private boolean ready() throws IOException {
        if (ticks >= HOME) return true; if (ticks < EARLY) return false;
        String[] s = cardStatus(); return s[2].equals("0") || s[5].equals("1");
    }
    /** Another card, out of sight: the last picture stays, dimmed, until the phone
     *  has settled, so that none of its menus and notes about cards flash by. */
    private void change(String name) throws IOException {
        File f = cardNamed(name); boolean full = cardStatus()[2].equals("1"); if (!full && f == null) { prefs.edit().putString("card", "").commit(); return; }
        boolean rw = f != null && writable(name) && ticks >= HOME, quiet = !full && !rw; // nothing to hide then
        if (!quiet) { hidden = true; veil(true); } say(f == null ? "Removing the MMC..." : full ? "Swapping MMC..." : "Mounting new MMC...", false);
        try {
            if (full) { remove(); core.command("card close"); pass(SECOND * 3 / 2); for (int i = 0; i < 20 && safe(); i++) pass(SECOND / 4); }
            prefs.edit().putString("card", "").commit(); if (f == null) return;
            describe(f); core.command("card set ITERUM_CARD_MODE " + (writable(name) ? "rw" : "ro"));
            core.command("card set ITERUM_CARD_RECOVERY 0"); core.command("card open " + f.getPath()); prefs.edit().putString("card", name).putBoolean("ready:" + name, true).commit();
            if (quiet && ticks >= HOME) pass(3 * SECOND); // time to read that it went in
            if (rw && await(this::inserted, 5)) { for (int i = 0; i < 40 && inserted(); i++) pass(SECOND / 4); pass(SECOND / 2); } // it fades
        } finally { if (!quiet) { hidden = false; any = false; show(); veil(false); } say(null, false); }
    }

    /** The battery as the core is told of it. A phone that follows this device is
     *  kept from running empty, which would switch it off. */
    volatile int level = 100;
    /** Whether this device is on a charger. */
    volatile boolean charging;
    String battery() {
        String b = prefs.getString("battery", "device"); if (gameMode()) return "charge 100 load auto charger off"; // no notes about it over a game
        if (b.equals("off")) return b;
        return "charge " + (b.equals("device") ? Math.max(10, level) : Integer.parseInt(b)) + " load auto charger " + (charging && b.equals("device") ? "on" : "off");
    }

    /** Tells Android how much work a slice is, so that it picks a fitting core and clock. */
    private Object hints(int... threads) {
        if (Build.VERSION.SDK_INT < 31) return null;
        try { PerformanceHintManager m = context.getSystemService(PerformanceHintManager.class); return m == null ? null : m.createHintSession(threads, TIME * 6 / 10); }
        catch (RuntimeException e) { return null; }
    }

    private void life() {
        android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_DISPLAY);
        Sound sound = new Sound(); String end = null; Object hint = null; core = null; ticks = 0; any = false;
        try {
            say(null, false);
            Model model = Model.of(prefs); File firmware = new File(context.getFilesDir(), "firmware"), mcu = new File(firmware, model.mcu), ppm = new File(firmware, model.ppm);
            asset(model.mcu, mcu); asset(model.ppm, ppm); if (model.audio != null) asset(model.audio, new File(firmware, model.audio));
            if (!prefs.getBoolean(model.seeded(), false)) { // a phone that has been through its first start; the QD is already on
                for (String n : context.getAssets().list(model.seed)) asset(model.seed + "/" + n, n.equals("clean.phone") ? clean() : new File(state(), model.memory + "/" + n));
                prefs.edit().putBoolean(model.seeded(), true).commit();
            }
            clear(state()); clear(cards());
            Map<String, String> set = new HashMap<>(); describe(); mark = null;
            if (DebugLog.on()) set.put("ITERUM_TRACE_MMC", "1");
            set.put("ITERUM_STATE_DIR", state().getPath());
            final boolean game = gameMode(); playing = false; linux = null; hidden = false; if (game) prefs.edit().putString("card", "").commit();
            set.put("ITERUM_SYNC_PC_CLOCK", game || prefs.getBoolean("clock", true) ? "1" : "0"); // saved games carry the right date
            if (game && clean().isFile()) set.put("ITERUM_THAW", clean().getPath());
            set.put("ITERUM_OC", String.valueOf(prefs.getInt("cpu", 1)));
            set.put("ITERUM_CARD_RECOVERY", "0"); // never a long search
            set.put("ITERUM_RAM", String.valueOf(prefs.getInt("ram", 16)));
            if (model.audio != null) set.put("ITERUM_ADSP_FIRMWARE", new File(firmware, model.audio).getPath());
            if (!prefs.getString("network", "").isEmpty()) set.put("ITERUM_ROAMING", prefs.getString("network", ""));
            if (!battery().equals("off")) set.put("ITERUM_BATTERY", battery());
            File card = card(); String soon = null; Done soonDone = null;
            if (card != null && unknown(card)) { soon = card.getName(); card = null; } // put in once the phone is up and the ID is found
            if (soon != null && !model.swaps) { // no way to put it in later: its ID comes first
                say("Calculating the card's ID...", false); prefs.edit().putString("card", "").commit();
                Map<String, String> first = new HashMap<>(set); core = new Core(model.board, mcu, ppm, first, new File(context.getFilesDir(), "log.txt"));
                core.command("card prepare " + cardNamed(soon).getPath()); while (core.command("card prepared").get(0).endsWith("busy")) core.command("run 1000000");
                core.close(); prefs.edit().putString("card", soon).putBoolean("ready:" + soon, true).commit(); card = card(); soon = null; say(null, false);
            }
            if (card != null) { describe(card); set.put("ITERUM_CARD", card.getPath()); set.put("ITERUM_CARD_MODE", writable(card.getName()) ? "rw" : "ro"); }
            core = new Core(model.board, mcu, ppm, set, new File(context.getFilesDir(), "log.txt"));
            start = () -> {
                Map<String, String> s = new HashMap<>(set); s.put("ITERUM_OC", String.valueOf(prefs.getInt("cpu", 1))); if (clean().isFile()) s.put("ITERUM_THAW", clean().getPath());
                if (DebugLog.on()) s.put("ITERUM_TRACE_MMC", "1"); else s.remove("ITERUM_TRACE_MMC");
                return new Core(model.board, mcu, ppm, s, new File(context.getFilesDir(), "log.txt"));
            };
            int hinted = core.threadId(); used = false; hint = hints(hinted, android.os.Process.myTid());
            if (soon != null) core.command("card prepare " + cardNamed(soon).getPath());
            if (game) { boolean thawed = core.thawed(); if (thawed) ticks = HOME; DebugLog.note(thawed ? "FASTBOOT the kept phone was restored" : "FASTBOOT no phone to restore: it starts from reset"); settle(thawed); }
            int menus = 0; long asked = 0, due = System.nanoTime(), from = due, fromTicks = 0, fromFrames = -1; double load = 0;
            waiting = null; String late = null, code = null; Done lateDone = null; // a change asked for while the phone still starts
            while (true) {
                if (used) { used = false; if (!asked()) renewed(); due = from = System.nanoTime(); fromTicks = ticks; fromFrames = -1; }
                if (core != null && core.threadId() != hinted) {
                    hinted = core.threadId(); if (Build.VERSION.SDK_INT >= 31 && hint != null) ((PerformanceHintManager.Session) hint).close(); hint = hints(hinted, android.os.Process.myTid());
                }
                waiting = late != null ? lateDone : soonDone; waitingFor = late != null ? late : soon;
                List<String> now = new ArrayList<>(); boolean save, leave; String swap, next; Done done;
                synchronized (lock) {
                    if ((!running || game && !playing) && !saveNow && wanted && extra.isEmpty() && cardWanted == null && codeWanted == null && gameWanted == null && !leaveWanted) {
                        sound.close();
                        while ((!running || game && !playing) && wanted && !saveNow && extra.isEmpty() && cardWanted == null && codeWanted == null && gameWanted == null && !leaveWanted) lock.wait();
                        due = from = System.nanoTime(); fromTicks = ticks; fromFrames = -1; load = 0; mark = null;
                        if (Build.VERSION.SDK_INT >= 31 && hint != null) ((PerformanceHintManager.Session) hint).close();
                        hint = hints(core.threadId(), android.os.Process.myTid()); // the old one may not outlive a stay in the background
                    }
                    if (!wanted) break;
                    next = gameWanted; gameWanted = null; leave = leaveWanted; if (next == null) leaveWanted = false;
                    save = saveNow; saveNow = false; now.addAll(extra); extra.clear(); swap = cardWanted; done = cardDone; cardWanted = null; cardDone = null;
                    if (codeWanted != null) { if (code == null && ticks < HOME) say("Waiting for the phone to start...", false); code = codeWanted; codeWanted = null; }
                }
                for (String c : now) {
                    if (c.equals("release-all")) for (String k : KeypadView.NAMES) core.command("release " + k);
                    else core.command(c);
                }
                if (swap != null && !ready()) { late = swap; lateDone = done; swap = null; say("Waiting for the phone to start...", false); }
                if (late != null && ready()) { swap = late; done = lateDone; late = null; lateDone = null; }
                if (swap != null) {
                    File into = cardNamed(swap); if (soonDone != null) soonDone.now(null); soon = null; soonDone = null;
                    if (into != null && unknown(into)) { core.command("card prepare " + into.getPath()); soon = swap; soonDone = done; swap = null; asked = 0; prefs.edit().putString("card", soon).commit(); }
                }
                if (soon != null && ticks >= EARLY && System.nanoTime() - asked > 200000000L) {
                    asked = System.nanoTime(); String[] s = core.command("card prepared").get(0).split(" ");
                    if (s[1].equals("busy")) say("Calculating the card's ID...", false);
                    else { swap = soon; done = soonDone; soon = null; soonDone = null; }
                }
                if (swap != null) {
                    String problem = null;
                    sound.close(); try { change(swap); } catch (Core.Failure e) { if (!e.refused) { if (done != null) done.now(null); throw e; } problem = e.getMessage(); }
                    if (done != null) done.now(problem); due = from = System.nanoTime(); fromTicks = ticks; fromFrames = -1;
                }
                if (code != null && ticks >= HOME && swap == null && late == null && soon == null) {
                    String problem = null; sound.close(); say("Dialing " + code + "...", false);
                    try { type(code); } catch (Core.Failure e) { if (!e.refused) throw e; problem = e.getMessage(); }
                    code = null; say(null, false); Done told; synchronized (lock) { told = codeDone; codeDone = null; } if (told != null) told.now(problem);
                    due = from = System.nanoTime(); fromTicks = ticks; fromFrames = -1;
                }
                if (game && (leave || next != null)) {
                    sound.close(); if (playing) { playing = false; if (next == null) screen.playing(false, null); boolean fresh = linux != null; finish(); DebugLog.note("GAME closed, its card is out"); mark = null; used = next == null && !fresh; } // the list of games is back while the phone still tidies up
                    if (next != null && !gone()) {
                        cardExport.using(next); String problem; File chosen = cardNamed(next); if (chosen != null) describe(chosen); long[] a = DebugLog.on() ? counters() : null; long from0 = System.nanoTime(); try { problem = begin(next); } catch (Core.Failure e) { if (!e.refused) throw e; problem = e.getMessage(); } boolean on = problem == null; synchronized (lock) { leaveWanted = false; }
                        if (a != null && linux == null) { DebugLog.note("GAME " + (on ? "to be seen" : problem.isEmpty() ? "given up while it loaded" : "not started: " + problem) + ", " + between(a, counters(), (System.nanoTime() - from0) / 1e9)); mark = null; }
                        if (on) { playing = true; hidden = false; any = false; menus = 0; barFor = barred() ? 1000 : -1; show(); }
                        if (gameWanted == null) screen.playing(on, on || problem.isEmpty() ? null : problem); if (!on) back();
                    }
                    if (gameWanted == null) say(null, false); due = from = System.nanoTime(); fromTicks = ticks; fromFrames = -1; continue;
                }
                if (save) core.command("save");
                if (!running || game && !playing) continue;
                boolean loud = prefs.getBoolean("sound", true) && !calling() && late == null && code == null;
                long begin = System.nanoTime(), slice = SLICE;
                List<String> pressed = keys.due(ticks);
                for (String c : pressed) core.send(c);
                core.send("run " + slice); core.send("frame"); if (loud) core.send("pcm");
                boolean measure = begin - from > 1000000000L || fromFrames < 0; if (measure) core.send("stats");
                core.flush();
                for (int i = 0; i < pressed.size(); i++) core.until("OK", null);
                core.until("OK", null); core.until("OK", frame); ticks += slice;
                if (game && linux == null) { menus = outside() ? menus + 1 : 0; barFor = menus > 0 || !barred() ? -1 : empty() ? 0 : barFor < 0 ? 1 : barFor + 1; }
                if (menus == 0) {
                    // A title bar that only passes between two screens is not shown.
                    if (barFor < 0 || barFor >= 40) show();
                } else if (menus == 1) {
                    // The phone's own screens stay out of sight, from the first one on.
                    screen.frame(new byte[frame.length]); any = false;
                }
                if (menus >= 30) { DebugLog.note("GAME ended: the phone is back in its own screens"); if (loud) core.until("OK", null); if (measure) core.until("OK", null); synchronized (lock) { leaveWanted = true; } menus = 0; continue; } // the game has ended
                if (loud) core.until("OK", null);
                long frames = measure ? Long.parseLong(core.until("OK", null).get(0).split(" ")[2]) : 0, t = System.nanoTime();
                if (DebugLog.on()) { slices++; longest = Math.max(longest, t - begin); if (t - begin > TIME) slow++; if (mark == null || t - markAt > 5000000000L) performance(load); } else mark = null;
                double part = (t - begin) / (double) TIME; load += (part - load) * (load == 0 ? 1 : .06);
                if (hint != null) ((PerformanceHintManager.Session) hint).reportActualWorkDuration(Math.max(1, (long) (part * TIME)));
                if (loud) { sound.play(core.sound, load, prefs.getBoolean("authenticSpeaker", true)); } else sound.close();
                if (measure) {
                    double s = (t - from) / 1e9; reach = (int) Math.round(100 / Math.max(.01, load));
                    if (fromFrames >= 0) screen.speed((int) Math.round((ticks - fromTicks) * 100.0 / SECOND / s), (frames - fromFrames) / s);
                    from = t; fromTicks = ticks; fromFrames = frames;
                }
                if (late != null || code != null) { due = System.nanoTime(); continue; } // someone is waiting for this start
                due += TIME; long wait = due - System.nanoTime();
                if (wait > 0) java.util.concurrent.locks.LockSupport.parkNanos(wait); else if (wait < -100000000L) due = System.nanoTime();
            }
        } catch (Core.Failure e) { end = e.off ? "The phone is off." : e.getMessage(); DebugLog.note("PHONE " + e.getMessage());
        } catch (IOException | InterruptedException | RuntimeException | OutOfMemoryError e) { end = String.valueOf(e.getMessage()); DebugLog.note("PHONE stopped: " + android.util.Log.getStackTraceString(e)); }
        sound.close();
        if (Build.VERSION.SDK_INT >= 31 && hint != null) ((PerformanceHintManager.Session) hint).close();
        if (core != null) core.close();
        linux = null; cardExport.released();
        cardExport.released();
        keys.reset(); Done done, told; String name; synchronized (lock) { told = codeDone; codeDone = null; codeWanted = null; done = cardDone; name = cardWanted; cardDone = null; cardWanted = null; extra.clear(); saveNow = false; }
        if (waiting != null) { prefs.edit().putString("card", waitingFor).commit(); waiting.now(null); waiting = null; }
        if (done != null) { prefs.edit().putString("card", name).commit(); done.now(null); }
        if (told != null) told.now(null);
        playing = false; synchronized (lock) { leaveWanted = false; if (end != null) gameWanted = null; }
        if (veiled) veil(false);
        if (end != null) say(end, true);
    }
}
