package org.iterum.ngage;

import android.app.*;
import android.content.*;
import android.database.Cursor;
import android.graphics.*;
import android.graphics.drawable.*;
import android.net.Uri;
import android.os.*;
import android.provider.OpenableColumns;
import android.view.*;
import android.widget.*;
import java.io.*;
import java.util.*;

public final class MainActivity extends Activity implements Phone.Screen {
    private static final int OPEN_CARD = 1, SAVE_LOG = 2, EXPORT_CARD = 3;
    private SharedPreferences prefs; private Phone phone; private ScreenView view; private KeypadView keypad; private Button settings, exit;
    private final Handler ui = new Handler(Looper.getMainLooper());
    private boolean stopped, visible, menus;
    private String exportName;
    private static boolean exporting, exiting, exitReady;
    // One phone for the app. Android may discard this window at any time it is out
    // of view and make a new one, which finds the phone and its work as they were.
    private static Phone shared; private static MainActivity top; private static boolean busy; private static String doing;
    /** The window to show things in: this one, or the one that has replaced it. */
    private MainActivity at() { return top != null ? top : this; }
    private void doing(String text) { doing = text; busy = true; at().view.status(text); }

    private int dp(float v) { return Math.round(v * getResources().getDisplayMetrics().density); }

    /** Screen on top in its own proportions, keypad below it, settings at the bottom. */
    private final class Layout extends ViewGroup {
        Layout() { super(MainActivity.this); setBackgroundColor(Look.BACK); }
        @Override protected void onMeasure(int ws, int hs) {
            int w = MeasureSpec.getSize(ws), h = MeasureSpec.getSize(hs); setMeasuredDimension(w, h);
            int left = getPaddingLeft(), top = getPaddingTop(), iw = w - left - getPaddingRight(), ih = h - top - getPaddingBottom();
            view.header("v" + version() + " (" + getPackageName() + ")");
            if (iw > ih) { // the picture in the middle, keys at both sides, Settings and Exit above them
                int gap = Math.round(view.strip()), sh = ih - 2 * gap, sw = Math.min(sh * ScreenView.W / ScreenView.H, iw - 2 * dp(210)), side = Math.min((iw - sw) / 2 - dp(6), dp(330));
                int button = Math.min(ih / (KeypadView.ROWS + 1), dp(66)), y = top + (ih - (KeypadView.ROWS + 1) * button) / 2, x = left + (iw - sw) / 2;
                exactly(view, sw, sh + 2 * gap); exactly(keypad, iw, KeypadView.ROWS * button); keypad.middle(iw - 2 * side); exactly(settings, side - dp(6), button - dp(6)); exactly(exit, side - dp(6), button - dp(6));
                places[0] = x; places[1] = top; places[2] = left; places[3] = y + button; places[4] = left + dp(3); places[6] = left + iw - side + dp(3); places[5] = places[7] = y + dp(3); return;
            }
            keypad.middle(0);
            // Rows of the same height: those of the keypad, Settings and Exit.
            int rows = KeypadView.ROWS + 2, gap = (int) Math.ceil(view.strip());
            // The keys give up to 1.5 dp a row if that makes the picture a whole number of times its size.
            float fits = Math.min(iw / (float) ScreenView.W, (ih - 2 * gap - rows * dp(39)) / (float) ScreenView.H), k = ScreenView.scale(fits);
            if (k == fits) k = Math.min(k, (ih - 2 * gap - rows * dp(40.5f)) / (float) ScreenView.H);
            int sh = Math.round(k * ScreenView.H);
            int button = Math.min((ih - 2 * gap - sh) / rows, dp(66)), kh = KeypadView.ROWS * button, spare = ih - 2 * gap - sh - rows * button; // a very tall display: some air
            exactly(view, iw, sh + 2 * gap); exactly(keypad, iw - dp(12), kh); exactly(settings, iw - dp(18), button - dp(6)); exactly(exit, iw - dp(18), button - dp(6));
            int y = top + spare / 2; places[0] = left; places[1] = y; y += sh + 2 * gap; places[2] = left + dp(6); places[3] = y; y += kh;
            places[4] = places[6] = left + dp(9); places[5] = y + dp(3); places[7] = y + button + dp(3);
        }
        private final int[] places = new int[8];
        private void exactly(View v, int w, int h) { v.measure(MeasureSpec.makeMeasureSpec(Math.max(1, w), MeasureSpec.EXACTLY), MeasureSpec.makeMeasureSpec(Math.max(1, h), MeasureSpec.EXACTLY)); }
        @Override protected void onLayout(boolean changed, int l, int t, int r, int b) {
            View[] all = {view, keypad, settings, exit};
            for (int i = 0; i < all.length; i++) all[i].layout(places[2 * i], places[2 * i + 1], places[2 * i] + all[i].getMeasuredWidth(), places[2 * i + 1] + all[i].getMeasuredHeight());
        }
    }

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        exportName = b == null ? null : b.getString("exportCard");
        prefs = getSharedPreferences("iterum", MODE_PRIVATE); if (shared == null) shared = new Phone(getApplicationContext(), prefs); phone = shared; top = this; DebugLog.set(getApplicationContext(), prefs.getBoolean("debug", false)); stopped = phone.off(); if (!busy && exportName == null) rename();
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        view = new ScreenView(this); view.filter(prefs.getString("filter", "smooth-lcd"));
        keypad = new KeypadView(this, (name, down) -> {
            if (stopped) { if (down && name.equals("power") && !busy) start(); return; }
            if (busy && phone.gameMode()) { if (down && name.equals("end")) leave(); return; }
            if (menus) free(); // a key can only be reached with every window closed
            if (phone.gameMode() && phone.whole() == null) { // the phone itself is out of reach: only what a game uses
                if (name.equals("power") || name.equals("menu")) return;
                if (name.equals("end")) { if (down) leave(); return; }
            }
            if (down) phone.keys.press(name); else phone.keys.release(name);
        });
        keypad.vibrate = prefs.getBoolean("vibrate", true);
        settings = button("Settings", Look.BUTTON); settings.setOnClickListener(v -> open());
        exit = button("Exit", Look.RED); exit.setOnClickListener(v -> leave());
        Layout root = new Layout(); root.addView(view); root.addView(keypad); root.addView(settings); root.addView(exit);
        if (Build.VERSION.SDK_INT >= 28) { WindowManager.LayoutParams p = getWindow().getAttributes(); p.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES; getWindow().setAttributes(p); }
        root.setOnApplyWindowInsetsListener((v, in) -> { // clear of Android's bars and the camera, on this app's own background
            int l = in.getSystemWindowInsetLeft(), t = in.getSystemWindowInsetTop(), r = in.getSystemWindowInsetRight(), u = in.getSystemWindowInsetBottom();
            if (Build.VERSION.SDK_INT >= 28 && in.getDisplayCutout() != null) { DisplayCutout c = in.getDisplayCutout(); l = Math.max(l, c.getSafeInsetLeft()); t = Math.max(t, c.getSafeInsetTop()); r = Math.max(r, c.getSafeInsetRight()); u = Math.max(u, c.getSafeInsetBottom()); }
            if (getResources().getConfiguration().orientation == android.content.res.Configuration.ORIENTATION_LANDSCAPE) l = r = Math.max(l, r); // the picture stays in the middle
            v.setPadding(l, t, r, u); return in; });
        setContentView(root); view.model(shown()); if (exiting) coverExit(); phone.attach(this); if (busy) ui.post(() -> { if (busy) view.status(doing); }); turn(); wide(getResources().getConfiguration());
        Intent power = registerReceiver(charge, new IntentFilter(Intent.ACTION_BATTERY_CHANGED)); if (power != null) charge.onReceive(this, power);
        registerReceiver(unplugged, new IntentFilter(android.media.AudioManager.ACTION_AUDIO_BECOMING_NOISY));
    }
    private Button button(String text, int colour) {
        Button b = new Button(this); b.setText(text); b.setAllCaps(false); b.setTextSize(17); b.setTypeface(Typeface.DEFAULT); b.setTextColor(Look.TEXT); b.setPadding(0, 0, 0, 0); b.setStateListAnimator(null);
        GradientDrawable g = new GradientDrawable(); g.setColor(colour); g.setCornerRadius(dp(18));
        b.setBackground(new RippleDrawable(android.content.res.ColorStateList.valueOf(0x60f5b659), g, null)); return b;
    }
    private void leave() {
        keypad.releaseAll(); if (busy && asking == null && phone.gameMode() && doing != null && doing.startsWith("Starting ")) { doing("Closing the game..."); phone.leave(); return; } // given up while it loads
        if (busy || asking != null || exportName != null) return;
        if (phone.gameMode()) { if (phone.playing()) leaveGame(); else gameMenu(); return; }
        hold();
        asking = new Prompt(this).setTitle("Exit Project ITERUM?").setMessage("The phone will be switched off. Everything saved on it is kept, but a game's progress since its last save is lost.").setNegativeButton("Cancel", null)
            .setPositiveButton("Exit", (d, w) -> exitApp()).show();
        asking.setOnDismissListener(d -> { asking = null; free(); games(); });
    }
    /** The list stays where it is behind the question. */
    private void askExit() {
        if (busy || exiting || asking != null) return;
        asking = new Prompt(this).setTitle("Exit Project ITERUM?").setMessage("The phone will be saved and the app will close.").setNegativeButton("Cancel", null).setPositiveButton("Exit", (d, w) -> exitApp()).show();
        asking.setOnDismissListener(d -> asking = null);
    }
    /** The app is closing, not a game. Never expose the phone behind the menu. */
    private void exitApp() {
        if (busy || exiting) return;
        exiting = true; exitReady = false; doing("Saving...");
        keypad.releaseAll();
        // Keep the sheet in front until the task closes; also replace the activity
        // underneath it so that Android cannot reveal the keypad during dismissal.
        if (sheet != null) sheet.closing();
        coverExit();
        new Thread(() -> {
            phone.stop();
            ui.post(() -> {
                exitReady = true;
                at().finishAndRemoveTask();
            });
        }, "exit").start();
    }
    private void coverExit() {
        TextView cover = new TextView(this);
        cover.setBackgroundColor(Look.BACK);
        cover.setTextColor(Look.QUIET);
        cover.setTextSize(17);
        cover.setGravity(Gravity.CENTER);
        cover.setText("Saving...");
        cover.setClickable(true);
        setContentView(cover);
    }
    @Override protected void onSaveInstanceState(Bundle state) {
        super.onSaveInstanceState(state);
        if (exportName != null) state.putString("exportCard", exportName);
    }
    @Override protected void onStart() { super.onStart(); visible = true; if (exiting) { if (exitReady) finishAndRemoveTask(); return; } free(); games(); }
    /** Headphones that come off do not send the phone's sound to the speaker. */
    private final BroadcastReceiver unplugged = new BroadcastReceiver() { @Override public void onReceive(Context c, Intent i) {
        if (!visible || stopped || busy || menus || !phone.alive() || !prefs.getBoolean("sound", true)) return;
        keypad.releaseAll(); hold();
        asking = new Prompt(MainActivity.this).setTitle("Paused").setMessage("Your headphones were disconnected.").setPositiveButton("Continue", null).show();
        asking.setOnDismissListener(d -> { asking = null; free(); games(); });
    } };
    /** The phone stands still while Settings or the question of Exit is open, and
     *  goes on when that window is gone: not when Android says who has the focus,
     *  which may come late or never. */
    private void hold() { menus = true; if (phone.alive()) phone.pause(); }
    private void free() { if (exiting || sheet != null || asking != null) return; menus = false; if (visible && !busy && !stopped) phone.resume(); }
    private Dialog asking;
    @Override protected void onStop() { super.onStop(); visible = false; keypad.releaseAll(); if (!exiting && top == this && phone.alive()) phone.pause(); }
    // --- the way the device is held
    private void turn() {
        String t = prefs.getString("turn", "auto"); setRequestedOrientation(t.equals("portrait") ? android.content.pm.ActivityInfo.SCREEN_ORIENTATION_PORTRAIT : t.equals("landscape") ? android.content.pm.ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE : android.content.pm.ActivityInfo.SCREEN_ORIENTATION_FULL_USER);
    }
    @Override public void onConfigurationChanged(android.content.res.Configuration c) { super.onConfigurationChanged(c); keypad.releaseAll(); wide(c); ui.postDelayed(this::turned, 200); }
    private void turned() { if (sheet != null && !busy && sheet.turned(getResources().getConfiguration().orientation == android.content.res.Configuration.ORIENTATION_LANDSCAPE)) gameMenu(); }
    /** Held sideways every bit of height counts: Android's bars step aside. */
    private void wide(android.content.res.Configuration c) {
        boolean w = c.orientation == android.content.res.Configuration.ORIENTATION_LANDSCAPE;
        getWindow().getDecorView().setSystemUiVisibility(w ? View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION : 0);
    }
    /** This device's own battery, for a phone that follows it. */
    private final BroadcastReceiver charge = new BroadcastReceiver() { @Override public void onReceive(Context c, Intent i) {
        int full = i.getIntExtra(BatteryManager.EXTRA_SCALE, 100), at = i.getIntExtra(BatteryManager.EXTRA_LEVEL, full), l = full > 0 ? at * 100 / full : 100;
        boolean in = i.getIntExtra(BatteryManager.EXTRA_PLUGGED, 0) != 0; if (l == phone.level && in == phone.charging) return; phone.level = l; phone.charging = in; if (prefs.getString("battery", "device").equals("device") && phone.alive()) phone.later("battery " + phone.battery());
    } };
    @Override protected void onDestroy() { try { unregisterReceiver(charge); unregisterReceiver(unplugged); } catch (IllegalArgumentException ignored) { } if (asking != null) asking.dismiss(); leaveMenu(); super.onDestroy(); if (top != this) return; top = null; phone.attach(null); if (isFinishing()) { if (exiting) { exiting = exitReady = busy = false; doing = null; } else { Phone p = phone; new Thread(p::stop).start(); } } }
    @Override public void onBackPressed() { if (!exiting) moveTaskToBack(true); }

    @Override public void frame(byte[] pixels) { view.frame(pixels); }
    @Override public void status(String text, boolean end) { ui.post(() -> { if (exiting || isDestroyed()) return; stopped = end; if (end) { keypad.releaseAll(); view.off(); } view.status(exporting ? doing : end ? text + "  Press power to start." : text); if (end && phone.gameMode()) { if (!exporting) busy = false; games(); if (!text.equals("The phone is off.")) message("Game Mode", text); } }); }
    @Override public void veil(boolean on) { view.veil(on); }
    @Override public void playing(boolean on, String problem) { ui.post(() -> { if (exiting || exporting || isDestroyed()) return; busy = false; doing = null; view.status(null); view.model(shown()); if (on) leaveMenu(); else view.off(); games(); if (problem != null) message("Game Mode", problem); }); }
    @Override public void speed(int percent, double fps) { ui.post(() -> view.speed("Performance: " + percent + "%\nFPS: " + Math.round(fps))); }
    private void start() { stopped = false; if (visible) phone.resume(); }

    /** Work beside the phone, which goes on unless it has to be off for this. A
     *  phone that was off stays off. */
    private void work(String message, boolean off, Work work, Runnable after) {
        boolean on = off && phone.alive(); if (on) at().view.off(); doing(message);
        new Thread(() -> {
            String problem = null; if (off) phone.stop();
            try { work.run(); } catch (IOException | RuntimeException | OutOfMemoryError e) { problem = e.getMessage() == null ? e.toString() : e.getMessage(); }
            String p = problem;
            ui.post(() -> { busy = false; if (on) at().start(); else at().idle(); if (p == null && after != null) after.run(); at().games(); if (p != null) message("Not possible", p); });
        }, "work").start();
    }
    private void idle() { if (visible && !stopped && phone.alive()) phone.resume(); view.status(stopped ? "The phone is off.  Press power to start." : null); }
    /** A card in or out of the slot. The QD takes it as it runs. */
    private void swap(String name, Runnable after) { swap(name, after, null); }
    private void swap(String name, Runnable after, Runnable failed) {
        if (phone.gameMode()) { if (name.isEmpty()) { if (after != null) after.run(); games(); } else play(name); return; }
        if (!Model.of(prefs).swaps) { // under the battery: off, change, on again
            work(name.isEmpty() ? "Removing the MMC..." : phone.card() != null ? "Swapping MMC..." : "Mounting new MMC...", true, () -> phone.swap(name, p -> { }), after); return;
        }
        doing(name.isEmpty() ? "Removing the MMC..." : phone.card() != null ? "Swapping MMC..." : "Mounting new MMC...");
        phone.swap(name, problem -> ui.post(() -> { busy = false; at().idle(); if (problem != null) { if (failed != null) failed.run(); message("MMC", problem); } else if (after != null) after.run(); }));
    }
    private interface Work { void run() throws IOException; }
    /** Every question and message of the app: their buttons are all of one color, whatever this Android makes of the theme. */
    private static final class Prompt extends AlertDialog.Builder {
        Prompt(Context c) { super(c); }
        @Override public AlertDialog create() {
            AlertDialog d = super.create(); d.create();
            for (int b : new int[]{AlertDialog.BUTTON_POSITIVE, AlertDialog.BUTTON_NEGATIVE, AlertDialog.BUTTON_NEUTRAL}) if (d.getButton(b) != null) d.getButton(b).setTextColor(Look.AMBER);
            return d;
        }
    }
    private void message(String title, String text) { MainActivity a = at(); if (!a.isFinishing() && !a.isDestroyed()) new Prompt(a).setTitle(title).setMessage(text).setPositiveButton("OK", null).show(); }

    // --- settings
    private boolean writable(File card) { return phone.writable(card.getName()); }
    private Sheet sheet;
    private Sheet sheet() { View root = (View) exit.getParent(); int low = root.getWidth() > root.getHeight() ? dp(3) : Math.max(0, root.getHeight() - root.getPaddingBottom() - exit.getBottom()); if (sheet == null) { sheet = new Sheet(this, exit.getHeight(), low); sheet.setOnDismissListener(d -> { if (d == sheet) leaveMenu(); }); } sheet.fit(exit.getHeight(), low); sheet.match = phone.gameMode(); return sheet; }
    private Sheet page(String title, Runnable back) { return sheet().page(title, back); }
    private void leaveMenu() { Sheet s = sheet; sheet = null; if (s != null) s.dismiss(); free(); }
    /** Back to the phone, then something that needs it. */
    private void go(Runnable act) { leaveMenu(); act.run(); }
    private void open() { keypad.releaseAll(); if (busy || exportName != null) return; hold(); menu(); }
    /** A short first page; what belongs together has a page of its own. */
    private void menu() {
        File card = phone.card(); Model m = Model.of(prefs);
        if (phone.gameMode()) {
            page("Settings", phone.playing() ? this::leaveMenu : this::gameMenu)
                .row("Game Mode", "On. Launch games directly with " + FAST, this::modes)
                .row("Hardware", "Display, sound, vibration, CPU and RAM", this::hardware)
                .row("Reset", "Erase internal saves and settings; imported games stay", this::erase)
                .row("Debugging", logName(), this::debugLog)
                .row("Changelog", "Version history and improvements", () -> page("Changelog", this::menu).text(CHANGES))
                .row("About", "Project information and credits", this::about); return;
        }
        page("Settings", this::leaveMenu)
            .row("Game Mode", "Off. Straight into games, powered by " + FAST, this::modes)
            .row("Device", m.name + ", " + m.version, this::models)
            .row("MMC", card == null ? "None" : title(card) + (writable(card) ? ", writable" : ", read-only"), this::cardMenu)
            .row("Display", "Screen rendering and layout orientation", this::display)
            .row("Sound and vibration", FEEL[feel()], () -> choose("Sound and vibration", this::menu, FEEL, feel(), i -> { prefs.edit().putBoolean("sound", i < 2).putBoolean("vibrate", i % 2 == 0).apply(); keypad.vibrate = i % 2 == 0; menu(); }))
            .row("Audio output", AUDIO[audioOutput()], this::audioProfile)
            .row("Hardware", "CPU clock speed, RAM capacity and battery", this::hardware)
            .row("Network and time", "Roaming, date and time", this::outside)
            .row("Restart and reset", stopped ? "The phone is off" : "Restart the phone, or reset it", this::again)
            .row("Debugging", logName(), this::debugLog)
            .row("Changelog", "Revision history", () -> page("Changelog", this::menu).text(CHANGES))
            .row("About", "Developed by RazvanG", this::about);
    }
    // --- a record for compatibility research
    private static String logName() { return DebugLog.on() ? "Logging on. MMC, firmware and performance" : "Logging off. Compatibility diagnostics"; }
    private TextView record; private long recorded;
    private void debugLog() {
        Sheet s = sheet(); s.match = true; s.page("Debugging", this::menu);
        s.toggle("Diagnostic logging", "Record MMC commands, firmware events and emulation performance. Enable when investigating an issue.", DebugLog.on(), on -> {
            prefs.edit().putBoolean("debug", on).apply(); if (!on) DebugLog.note("LOG Logging disabled"); DebugLog.set(getApplicationContext(), on); if (on) DebugLog.note("LOG Logging enabled"); phone.traced(); });
        record = s.record(); recorded = -1; s.bar("Copy log", null, false, this::copyLog).in(Look.BUTTON).bar("Clear log", null, false, this::clearLog).in(Look.RED); follow(record);
    }
    /** The page shows what comes in for as long as it is open. */
    private void follow(TextView t) {
        if (t != record || sheet == null || recorded >= 0 && !t.isAttachedToWindow()) return;
        long size = DebugLog.size(this); if (size != recorded) { boolean end = recorded < 0 || sheet.atEnd(); recorded = size; t.setText(DebugLog.tail(this, 32768)); if (end) sheet.toEnd(); }
        ui.postDelayed(() -> follow(t), 500);
    }
    private void clearLog() { DebugLog.clear(this); }
    private static final int CLIP = 250000; // what Android's clipboard takes for certain
    private void copyLog() {
        long size = DebugLog.size(this); if (size == 0) { toast("The log is empty"); return; }
        if (size <= CLIP) { copy(CLIP); toast("Log copied"); return; }
        new Prompt(this).setTitle("Copy log").setMessage(String.format(Locale.ROOT, "The log is %.1f MB, too long for the clipboard. Save all of it as a file, or copy the latest part.", size / 1048576.0))
            .setNeutralButton("Cancel", null).setNegativeButton("Copy the latest", (d, w) -> { copy(CLIP); toast("Latest part copied"); }).setPositiveButton("Save as a file", (d, w) -> {
                Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT); i.addCategory(Intent.CATEGORY_OPENABLE); i.setType("text/plain"); i.putExtra(Intent.EXTRA_TITLE, "ITERUM debug log " + new java.text.SimpleDateFormat("yyyy-MM-dd HHmm", Locale.ROOT).format(new Date()) + ".txt"); leaveMenu();
                try { startActivityForResult(i, SAVE_LOG); } catch (ActivityNotFoundException e) { message("Debugging", "This device has no file picker."); } }).show();
    }
    private void copy(int most) { ((ClipboardManager) getSystemService(CLIPBOARD_SERVICE)).setPrimaryClip(ClipData.newPlainText("ITERUM debug log", DebugLog.tail(this, most))); }
    private void saveLog(Uri to) {
        new Thread(() -> {
            String problem = null; try (OutputStream out = getContentResolver().openOutputStream(to, "wt")) { if (out == null) throw new IOException("The file cannot be written."); DebugLog.save(getApplicationContext(), out); }
            catch (IOException | RuntimeException e) { problem = String.valueOf(e.getMessage()); }
            String p = problem; ui.post(() -> { if (p != null) message("Debugging", p); else at().toast("Debug log saved"); });
        }, "log").start();
    }
    // --- Game Mode
    private static final String FAST = "FastBoot\u2122\ufe0e technology"; // written, not drawn as a picture
    private void modes() {
        boolean on = phone.gameMode();
        page("Game Mode", this::menu)
            .toggle("Game Mode", "Launch games directly without the phone menus.", on, enabled -> {
                if (enabled != on) { modes(); mode(); } // Keep the actual state visible until the change is confirmed/applied.
            })
            .text("Your games, instantly.\n\n"
                + "Game Mode turns ITERUM into a pure gaming machine. Pick a game and it starts: no start-up sequence, no home screen, no phone menus. Leave it, and you are back at your games, ready for the next one.\n\n"
                + "Powered by " + FAST + "\n\n"
                + "FastBoot\u2122\ufe0e was developed by RazvanG specifically for Project ITERUM. Instead of booting the phone, it restores a saved state of a complete N-Gage QD that is already up and running: processor, memory, flash and every chip, bit for bit, in a fraction of a second. It then sets the running clock to your device's time, inserts the game's MMC and hands you the screen at the game's first picture. When you leave, the game is closed, your saved progress is kept and a clean state is saved for the next launch.\n\n"
                + "It is not a shortcut around the hardware. The same low-level emulation runs underneath, at full accuracy. Only the waiting is gone.\n\n"
                + "It is one phone in both modes. Turn Game Mode off and the same N-Gage QD starts up with your saved games on it, for instance to copy them to an MMC with its Game manager. Back in Game Mode, it starts once out of sight, and from then on every launch is instant again.");
    }
    private void mode() {
        if (phone.gameMode()) {
            Runnable off = () -> go(() -> work("Restarting...", true, () -> prefs.edit().putBoolean("game", false).commit(), () -> { if (stopped) start(); }));
            new Prompt(this).setTitle("Turn Game Mode off?").setMessage("The phone will start up normally, with its own menus and all your saved games on it."
                + "\n\nWhen you turn Game Mode back on, it has to start the phone once more, which takes longer. After that, games start instantly again, for as long as Game Mode stays on."
                + (phone.playing() ? "\n\nThe game that is running will be closed. Its progress since the last save is lost." : "") + "\n\nProceed?")
                .setNegativeButton("No", null).setPositiveButton("Yes", (d, w) -> off.run()).show(); return;
        }
        if (!Model.of(prefs).swaps) { message("Game Mode", "Game Mode is for the N-Gage QD for now. Choose it under Device first."); return; }
        go(() -> work("Switching to Game Mode...", true, () -> prefs.edit().putBoolean("game", true).commit(), () -> { if (stopped) start(); }));
    }
    /** What Game Mode opens with, and comes back to after a game. */
    private void games() {
        if (exiting || isFinishing() || isDestroyed()) return;
        if (exit.getHeight() == 0) { ui.postDelayed(() -> { if (!isDestroyed()) games(); }, 30); return; } // not laid out yet
        if (phone.gameMode() && !phone.playing() && !busy && exportName == null && visible && sheet == null && asking == null) gameMenu();
    }
    private void gameMenu() {
        if (exiting) return;
        hold(); Sheet s = sheet().page("Game Mode ON!", "a Project ITERUM FastBoot\u2122\ufe0e module", "Exit", this::askExit, () -> moveTaskToBack(true));
        for (File c : saved()) details(s.slim(title(c), size(c), () -> go(() -> play(c.getName()))).held(() -> options(c)).about(), c, size(c), writable(c) ? ", R/W" : ", R/O");
        s.bar("Import MMC", null, false, this::pick).bar("Settings", null, false, this::menu);
    }
    private void play(String name) { if (busy || exportName != null) return; leaveMenu(); if (stopped) stopped = false; doing("Starting " + name.replaceFirst("\\.img$", "") + "..."); view.off(); phone.play(name); }
    private Model shown() { return phone.whole() != null ? phone.whole() : Model.of(prefs); }
    private void leaveGame() {
        hold(); File card = phone.card();
        asking = new Prompt(this).setTitle("Exit " + (card == null ? "the game" : title(card)) + "?").setMessage(phone.whole() != null ? "Linux is switched off and its card is taken out. What it has saved on the card is kept." : "Its progress since the last save is lost.").setNegativeButton("Cancel", null)
            .setPositiveButton("Exit", (d, w) -> { if (busy) return; view.off(); phone.leave(); }).show();
        asking.setOnDismissListener(d -> { asking = null; free(); games(); });
    }
    private Runnable displayBack() { return phone.gameMode() ? this::hardware : this::menu; }
    private void display() {
        String[] filters = {"nearest", "smooth", "lcd", "smooth-lcd"};
        String[] shown = {"Sharp pixels", "Smooth scaling", "Authentic N-Gage LCD", "Smooth + N-Gage LCD"};
        String[] describes = {"Nearest-neighbor scaling. Keep the original pixels sharp.",
            "Bilinear scaling. Soften pixel edges without the LCD effect.",
            "Emulate the LCD color tones and pixel grid, with sharp scaling.",
            "Combine smooth scaling with the N-Gage LCD color tones and pixel grid."};
        String[] t = {"auto", "portrait", "landscape"};
        int fi = Math.max(0, Arrays.asList(filters).indexOf(view.filter));
        page("Display", displayBack())
            .row("Screen rendering", shown[fi] + ". Scaling and LCD appearance", () ->
                choose("Screen rendering", this::display, shown, describes, fi, i -> {
                    prefs.edit().putString("filter", filters[i]).apply(); view.filter(filters[i]); display();
                }))
            .row("Orientation", turnName(prefs.getString("turn", "auto")) + ". Position the screen and keypad", () ->
                choose("Orientation", this::display,
                    new String[]{turnName(t[0]), turnName(t[1]), turnName(t[2])},
                    new String[]{"Rotate with your Android device.", "Keep the portrait screen and keypad layout.", "Use the landscape layout with controls at both sides."},
                    Arrays.asList(t).indexOf(prefs.getString("turn", "auto")), i -> {
                        prefs.edit().putString("turn", t[i]).apply(); turn(); display();
                    }));
    }
    private void soundSettings() {
        page("Sound", this::hardware)
            .toggle("Sound playback", "Play audio generated by the emulated N-Gage.", prefs.getBoolean("sound", true),
                on -> prefs.edit().putBoolean("sound", on).apply())
            .row("Audio output", AUDIO[audioOutput()] + ". Select the speaker sound profile", this::audioProfile);
    }
    private void audioProfile() {
        Runnable back = phone.gameMode() ? this::soundSettings : this::menu;
        choose("Audio output", back, AUDIO,
            new String[]{"Reproduce the measured N-Gage speaker character using the 512-tap acoustic filter (default).",
                "Play the original digital audio without speaker emulation."},
            audioOutput(), i -> { prefs.edit().putBoolean("authenticSpeaker", i == 0).apply(); back.run(); });
    }
    private static final int[] CPU_SPEEDS = {1, 2, 3, 4, 6};
    private static final String[] CPU_NAMES = {"Stock (104 MHz)", "2x (208 MHz)", "3x (312 MHz)", "4x (416 MHz)", "6x (624 MHz)"};
    private static final int[] RAM_SIZES = {16, 24, 32};
    private static final String[] RAM_NAMES = {"Stock (16 MB)", "24 MB", "32 MB"};
    private void hardware() {
        int si = Math.max(0, Arrays.binarySearch(CPU_SPEEDS, prefs.getInt("cpu", 1)));
        int ri = Math.max(0, Arrays.binarySearch(RAM_SIZES, prefs.getInt("ram", 16)));
        Sheet s = page("Hardware", this::menu);
        if (phone.gameMode()) s
            .row("Display", "Screen rendering and layout orientation", this::display)
            .row("Sound", (prefs.getBoolean("sound", true) ? "On. " : "Off. ") + AUDIO[audioOutput()], this::soundSettings)
            .toggle("Keypad vibration", "Haptic feedback when pressing the on-screen keypad.", prefs.getBoolean("vibrate", true),
                on -> { prefs.edit().putBoolean("vibrate", on).apply(); keypad.vibrate = on; });
        s.row("CPU clock speed", CPU_NAMES[si] + ". Emulated processor frequency", this::cpuClock)
            .row("RAM capacity", RAM_NAMES[ri] + ". Changes restart the phone and discard unsaved progress", this::ramCapacity);
        if (!phone.gameMode()) s.row("Battery", batteryName(prefs.getString("battery", "device")), this::batteries);
    }
    private void cpuClock() {
        int si = Math.max(0, Arrays.binarySearch(CPU_SPEEDS, prefs.getInt("cpu", 1)));
        choose("CPU clock speed", this::hardware, CPU_NAMES,
            new String[]{"Original processor frequency. Recommended for accurate timing.",
                "Moderate overclock; additional CPU headroom for games.",
                "Higher CPU throughput for demanding games.",
                "Aggressive overclock; may increase host CPU load.",
                "Maximum selectable overclock; may affect game timing and host performance."},
            si, i -> { prefs.edit().putInt("cpu", CPU_SPEEDS[i]).apply(); if (phone.alive()) phone.later("oc " + CPU_SPEEDS[i]); hardware(); });
    }
    private void ramCapacity() {
        int ram = prefs.getInt("ram", 16), ri = Math.max(0, Arrays.binarySearch(RAM_SIZES, ram));
        choose("RAM capacity", this::hardware, RAM_NAMES,
            new String[]{"Original N-Gage RAM capacity. Changing the capacity restarts the phone.",
                "Add 8 MB of emulated RAM. Changing the capacity restarts the phone.",
                "Double the original RAM. Changing the capacity restarts the phone."},
            ri, i -> { if (RAM_SIZES[i] == ram) hardware(); else go(() -> work("Restarting...", true, () -> prefs.edit().putInt("ram", RAM_SIZES[i]).commit(), null)); });
    }
    private void outside() {
        page("Network and time", this::menu)
            .row("Network", Networks.name(prefs.getString("network", "")) + ". A change restarts the phone", this::networks)
            .row("Date and time", prefs.getBoolean("clock", true) ? "Same as this device" : "Set on the phone", this::clock);
    }
    private void again() {
        page("Restart and reset", this::menu)
            .row(stopped ? "Switch the phone on" : "Restart the phone", stopped ? "It is off" : "Unsaved game progress is lost", () -> go(() -> { if (stopped) start(); else work("Restarting...", true, () -> { }, null); }))
            .row("Reset the settings", "Nokia's *#7780#. Contacts, messages and games stay", () -> reset("*#7780#", "Reset the settings?", "The phone's settings go back to their original values. Contacts, messages, applications and saved games stay."))
            .row("Reset everything", "Nokia's *#7370#. The phone is as new", () -> reset("*#7370#", "Reset everything?", "The phone formats its own memory. Everything that was not on it when new is lost: contacts, messages, settings, applications and saved games. Memory cards stay."))
            .row("Replace the phone's memory", "Only for a phone that no longer starts", this::erase);
    }
    /** As on the real phone: its own code, its own question and its own lock code. */
    private void reset(String code, String title, String text) {
        new Prompt(this).setTitle(title).setMessage(text + "\n\n" + code + " will be dialed for you, which closes what is open on the phone. Then answer the phone's question with Yes and enter its lock code: 12345, unless you have changed it.").setNegativeButton("Cancel", null)
            .setPositiveButton("Continue", (d, w) -> go(() -> { if (stopped) start(); doing("Dialing " + code + "..."); phone.dial(code, problem -> ui.post(() -> { busy = false; at().idle(); if (problem != null) message("Reset", problem); })); })).show();
    }
    /** As it is written in this app, so every place shows the version that is installed. */
    private String version() { try { return getPackageManager().getPackageInfo(getPackageName(), 0).versionName; } catch (android.content.pm.PackageManager.NameNotFoundException e) { return ""; } }
    @SuppressWarnings("deprecation") private int versionCode() { try { return getPackageManager().getPackageInfo(getPackageName(), 0).versionCode; } catch (android.content.pm.PackageManager.NameNotFoundException e) { return 0; } }
    private static final String CHANGES = String.join("\n",
        "v0.51.1-internal", "",
        "\u2022 Android only: Exit in the list of games asks before it closes the app",
        "\u2022 Android only: messages below the phone's screen, such as the name of a game that is starting, have the same color as Performance and FPS",
        "\u2022 Android only: Cancel, Exit and all other buttons have the same color in every prompt", "",
        "v0.51-internal", "",
        "\u2022 Android only: Linux for the N-Gage works in Game Mode. Import nglinux.zip, and it starts from the list of games on a phone of its own, a first N-Gage or, if you choose so by holding it, an N-Gage QD. Exit takes its card out and brings your phone back",
        "\u2022 Linux runs on the emulated N-Gage: the processor can wait for an interrupt, as other operating systems ask it to. Before, they stopped with \"unsupported ARM instruction 0xee070f90\"",
        "\u2022 Bluetooth starts in Linux: the emulated module now also answers questions about its settings, with the answers of its original firmware", "",
        "v0.47-internal", "",
        "\u2022 Fixed an interface flash on Exit: Game Mode stays visible while the phone saves and closes, without revealing the emulator display or keypad", "",
        "v0.46-internal", "",
        "\u2022 Game Mode: hold a game and choose Export to save its complete virtual MMC image as an .img file",
        "\u2022 Export includes bytes already saved to the card, waits for pending card writes, and leaves the imported card unchanged", "",
        "v0.45.1-internal", "",
        "\u2022 Game Mode Settings reorganized into Game Mode, Hardware, Reset, Debugging, Changelog and About",
        "\u2022 Hardware groups display, sound, keypad vibration, CPU clock speed and RAM capacity, with more precise names and descriptions",
        "\u2022 Radio Time-style switches for Game Mode, sound playback, keypad vibration and diagnostic logging. Authentic N-Gage remains the default audio output", "",
        "v0.45-internal", "",
        "\u2022 Authentic N-Gage speaker emulation is the default for N-Gage and N-Gage QD. A 512-tap acoustic FIR model was derived from physical hardware and validated against Jungle",
        "\u2022 Clean audio remains selectable in Audio output. The original guest audio DSP, audio timing and game state are unchanged", "",
        "v0.44.2-internal", "",
        "\u2022 About: special thanks have their own section", "",
        "v0.44.1-internal", "",
        "\u2022 Fixed: opening ITERUM stopped the music of other apps, also in the car. Music now plays on, with the game's sound beside it. The game is still silent during calls",
        "\u2022 The debug log can be read in the app, copied and cleared", "",
        "v0.44-internal", "",
        "\u2022 Debug log in Settings: an optional record of the memory card, the firmware and the performance, for compatibility research. Off unless you turn it on",
        "\u2022 The list of games opens faster: what is on each card is remembered, and read again only when the card has changed",
        "\u2022 Fixed: the phone's previous picture could stay on the screen for a moment after a game had ended",
        "\u2022 More about ITERUM, its limits and credits in About", "",
        "v0.43.6-internal", "",
        "\u2022 Fixed: home-made applications and games that keep Nokia's title bar did not start in Game Mode",
        "\u2022 A game that shows such a screen halfway is no longer closed", "",
        "v0.43.5-internal", "",
        "\u2022 Imported games are read-only, as they were from the factory. Hold one to make it writable",
        "\u2022 A long name that has slid to its end starts over",
        "\u2022 End closes a game that is still loading",
        "\u2022 Every game gets a phone that has just been switched on: nothing is left of the one before it",
        "\u2022 Fixed: \"App. closed SoundServer\" after a game had been left while it was loading",
        "\u2022 Fixed: writable games that take long to load were given up too early", "",
        "v0.43.4-internal", "",
        "\u2022 Game Mode: Import MMC, Settings and Exit stay below the list of games, which scrolls",
        "\u2022 Hold a game to rename it, to make it read-only or writable, or to delete it",
        "\u2022 Every game shows whether its card is read-only (R/O) or writable (R/W)",
        "\u2022 In Game Mode, non-ECP games are writable from the start; ECP games stay read-only",
        "\u2022 Every game has a button of the same size; a long name slides by", "",
        "v0.43.3-internal", "",
        "\u2022 Fixed a game that needed long for its very first start being given up in Game Mode",
        "\u2022 Game Mode: matching buttons on every page, and Reset instead of New QD", "",
        "v0.43.2-internal", "",
        "\u2022 One phone in both modes: games saved in Game Mode are on the phone when it is turned off",
        "\u2022 The app now opens in Game Mode, with an N-Gage QD that is already on: even the very first start is instant",
        "\u2022 A game that ends goes straight back to the list; the phone's home screen no longer shows",
        "\u2022 Fixed the list of games staying in front of a game that had just been added",
        "\u2022 No battery and charging notes in Game Mode", "",
        "v0.43-internal", "",
        "\u2022 Game Mode, powered by " + FAST + ": choose a game and it starts right away, without the phone's start-up, home screen or menus. For the N-Gage QD",
        "\u2022 In Game Mode the date and time are always those of this device, for saved games",
        "\u2022 Device and MMC are the new names of two settings", "",
        "v0.42.3-internal", "",
        "\u2022 The phone goes on when Android discards this app's window, for instance while a game is being chosen; it used to restart",
        "\u2022 Both of Nokia's resets, *#7780# and *#7370#, are in Settings", "",
        "v0.42.2-internal", "",
        "\u2022 The phone's Bluetooth application opens, switches on and searches, instead of a system error", "",
        "v0.42.1-internal", "",
        "\u2022 Fixed restarts of the first N-Gage when it was connected to its charger while starting",
        "\u2022 The phone can start while charging",
        "\u2022 The battery's current sensor is emulated", "",
        "v0.42-internal", "",
        "\u2022 The phone charges while this device does, with its own charging animation",
        "\u2022 Fixed a power chip error that crashed the phone when a charger was connected",
        "\u2022 Devices lists the firmware version and date of each phone", "",
        "v0.41-internal", "",
        "\u2022 The picture is now shown at a whole number of times its size where the display allows it, so that every pixel is the same size",
        "\u2022 The phone is silent during calls, and music in other apps pauses while it can be heard",
        "\u2022 Pauses when headphones are disconnected", "",
        "v0.40.4-internal", "",
        "\u2022 Shorter line above the picture", "",
        "v0.40.3-internal", "",
        "\u2022 New package name, so this is a separate app from the earlier builds",
        "\u2022 Settings are in groups, on a first page that needs no scrolling",
        "\u2022 Performance and FPS are always shown",
        "\u2022 Version code and package name in About, and a new line above the picture", "",
        "v0.40.2-internal", "",
        "\u2022 No scroll bar at the side of the settings pages", "",
        "v0.40.1-internal", "",
        "\u2022 New text in About", "",
        "v0.40-internal", "",
        "\u2022 Landscape: the soft keys are at the bottom, beside their words; Settings and Exit are at the top",
        "\u2022 The name and version stand above the picture, which is centered in landscape",
        "\u2022 The battery follows this device unless chosen otherwise",
        "\u2022 Sound and vibration are one setting", "",
        "v0.39-internal", "",
        "\u2022 Two phones to choose from: the N-Gage QD and the first N-Gage, each with its own memory",
        "\u2022 Landscape, with the keys at both sides of the picture",
        "\u2022 Battery level, also the one of this device",
        "\u2022 Roaming in 42 networks",
        "\u2022 A card goes in at once, without waiting for a phone that is already on",
        "\u2022 Cards can go in while the phone is still starting",
        "\u2022 New app icon", "",
        "v0.38-internal", "",
        "\u2022 Swapping the MMC happens out of sight, without the phone's menus and warnings",
        "\u2022 Read-only cards always swap, also while a game is loading",
        "\u2022 If a writable card is still in use, a clear message says what to do",
        "\u2022 The text in Changelog and About no longer turns yellow when pressed", "",
        "v0.37-internal", "",
        "\u2022 The phone always goes on after Settings, About included",
        "\u2022 The phone starts at its real speed, with its start-up sound",
        "\u2022 No long ID search left when starting with a card in the phone",
        "\u2022 Changing cards removes the old one the way the phone wants it, without its warning",
        "\u2022 Date and time has its own page with a choice",
        "\u2022 New app icon", "",
        "v0.36-internal", "",
        "\u2022 Fixed a CPU error that stopped some modified games",
        "\u2022 Fixed games that froze the phone after their card ID was calculated",
        "\u2022 Non-ECP cards are ready at once, without the long ID calculation",
        "\u2022 A card without nokia.dat gets a synthetic one",
        "\u2022 The ID in a dump's file name is no longer used",
        "\u2022 Saved cards: scrolling list with radio buttons",
        "\u2022 Card names keep their apostrophes",
        "\u2022 Smooth + N-Gage LCD is the default filter",
        "\u2022 New d-pad, aligned bottom row, consistent key names",
        "\u2022 Settings are full pages with a new look",
        "\u2022 The phone pauses while Settings is open",
        "\u2022 The virtual network is now called ITERUM",
        "\u2022 Changelog, and GitHub link in About", "",
        "v0.35-internal", "",
        "\u2022 First Android version: Nokia N-Gage QD with firmware 4.10, sound, live card swapping, .zip games, LCD filters and overclocking");
    private static final String[][] ABOUT = {
        {"", "Project ITERUM is a low-level emulation system for the Nokia N-Gage, developed with one goal: proper, accurate emulation of the original games through faithful reproduction of the original hardware.", "Rather than simulating the phone's software, ITERUM models the hardware beneath it and boots Nokia's genuine, unmodified firmware from reset. Both the N-Gage (Starship) and the N-Gage QD (Aquarius) are supported, each with its own memory layout, peripherals and behavior."},
        {"The hardware", "CPU and memory timing are based on genuine hardware measurements. The system also emulates the display, flash storage, memory cards, audio DSP, SIM, and a virtual cellular network.", "Hardware accuracy is an ongoing engineering goal rather than a claim of complete cycle-level verification."},
        {"Game Mode", "Game Mode starts your games directly on the N-Gage QD, without the phone's start-up, home screen or menus. It is powered by FastBoot\u2122\ufe0e, developed by RazvanG specifically for Project ITERUM: instead of booting the phone, it restores the saved state of one that is already running. The same low-level emulation runs underneath. If the saved state cannot be reused, ITERUM boots the phone again."},
        {"Memory cards and ECP", "Retail games use the original firmware's MMC and filesystem stack. ITERUM gives every virtual card an identity before it is inserted, as a real card has one. For games with Enhanced Copy Protection (ECP) it is worked out from the game's own data; the game itself is not changed.", "Read-only (R/O) cards behave like retail game cards and refuse to be written. Writable (R/W) cards behave like ordinary ones.", "Research and implementation: RazvanG, Project ITERUM / FeatureLab / SecurityLab."},
        {"Credits", "RazvanG: research, development and FastBoot\u2122\ufe0e."},
        {"Special thanks", "Michael Fitzmayer for his NEM-4 research and DSP firmware."},
        {"Trademarks", "Nokia and N-Gage are trademarks of Nokia Corporation. All games, their names and artwork belong to their respective owners. Project ITERUM is an independent project and is not affiliated with or endorsed by Nokia or any game publisher."}};
    private void about() {
        android.text.SpannableStringBuilder t = new android.text.SpannableStringBuilder(String.join("\n\n",
            "Project ITERUM: N-Gage Once More\nv" + version() + " for Android\nVersion code: " + versionCode() + "\nPackage name: " + getPackageName(),
            "Nokia firmware is required and is not distributed with ITERUM.",
            "Developed by RazvanG\ngithub.com/razvang-dev"));
        for (String[] part : ABOUT) { // a heading, then its paragraphs
            t.append("\n\n"); int from = t.length();
            if (!part[0].isEmpty()) { t.append(part[0]).append("\n"); t.setSpan(new android.text.style.StyleSpan(Typeface.BOLD), from, t.length(), 0); t.setSpan(new android.text.style.ForegroundColorSpan(Look.AMBER), from, t.length(), 0); }
            for (int i = 1; i < part.length; i++) t.append(i > 1 ? "\n\n" : "").append(part[i]);
        }
        String link = "github.com/razvang-dev"; int at = t.toString().indexOf(link); t.setSpan(new android.text.style.URLSpan("https://" + link) {
            @Override public void onClick(View v) { try { super.onClick(v); } catch (ActivityNotFoundException e) { toast("This device has no web browser."); } } }, at, at + link.length(), 0);
        page("About", this::menu).text(t);
    }
    private static final String[] AUDIO = {"Authentic N-Gage", "Clean audio"};
    private int audioOutput() { return prefs.getBoolean("authenticSpeaker", true) ? 0 : 1; }
    private static final String[] FEEL = {"Sound and key vibration", "Sound only", "Key vibration only", "Both off"};
    private int feel() { return (prefs.getBoolean("sound", true) ? 0 : 2) + (prefs.getBoolean("vibrate", true) ? 0 : 1); }
    private static String turnName(String t) { return t.equals("portrait") ? "Portrait" : t.equals("landscape") ? "Landscape" : "Follows this device"; }
    /** Two phones, each with its own memory; the card stays in the slot. */
    private void models() {
        Model now = Model.of(prefs); Sheet s = page("Device", this::menu);
        for (Model m : Model.values()) s.radio(m.name, m.firmware, m == now, () -> {
            if (m == now) menu(); else go(() -> work("Changing the phone...", true, () -> prefs.edit().putString("model", m.board).commit(), () -> at().view.model(m))); });
    }
    private static final String[] LEVELS = {"device", "off", "75", "50", "25", "15"};
    private static String batteryName(String b) { return b.equals("off") ? "Always full" : b.equals("device") ? "Same as this device" : b + "%"; }
    private void batteries() {
        String now = prefs.getString("battery", "device"); Sheet s = page("Battery", this::hardware);
        for (String b : LEVELS) s.radio(batteryName(b), b.equals("off") ? "Never runs down" : b.equals("device") ? phone.level + "% now" + (phone.charging ? ", charging" : "") : "Runs down from there, as a real one", b.equals(now), () -> {
            if (!b.equals(now)) { prefs.edit().putString("battery", b).apply(); if (phone.alive()) phone.later("battery " + phone.battery()); toast("The phone's bars follow slowly, or at its next start."); } hardware(); });
    }
    private void networks() {
        String now = prefs.getString("network", ""); Sheet s = page("Network", this::outside).radio("ITERUM", "Home network", now.isEmpty(), () -> network("", now));
        for (String[] n : Networks.ALL) s.radio(n[1], n[0] + ", roaming", n[2].equals(now), () -> network(n[2], now));
    }
    private void network(String code, String now) { if (code.equals(now)) outside(); else go(() -> work("Restarting...", true, () -> prefs.edit().putString("network", code).commit(), null)); }
    private void clock() {
        boolean same = prefs.getBoolean("clock", true); Sheet s = page("Date and time", this::outside);
        for (boolean b : new boolean[]{true, false}) s.radio(b ? "Same as this device" : "Set on the phone", b ? "Follows this device's date and time" : "The phone keeps its own, changed in its Clock", same == b, () -> {
            if (b != same) { prefs.edit().putBoolean("clock", b).apply(); toast("Applies when the phone next starts."); } outside(); });
    }
    private interface Pick { void at(int i); }
    private void choose(String title, Runnable back, String[] items, int now, Pick p) { choose(title, back, items, null, now, p); }
    private void choose(String title, Runnable back, String[] items, String[] descriptions, int now, Pick p) {
        Sheet s = page(title, back);
        for (int i = 0; i < items.length; i++) { int n = i; s.radio(items[i], descriptions == null ? null : descriptions[i], i == now, () -> p.at(n)); }
    }
    private void toast(String s) { Toast.makeText(this, s, Toast.LENGTH_SHORT).show(); }

    private void cardMenu() {
        File card = phone.card(); File[] cards = saved(); Sheet s = page("MMC", this::menu);
        String restart = Model.of(prefs).swaps ? "" : ". A change restarts the phone";
        s.row("Open a game", "A game .zip or a card image" + restart, this::pick);
        if (cards.length > 0) s.row("Saved cards", cards.length + (cards.length == 1 ? " card, " : " cards, ") + megabytes(cards) + " MB", () -> savedMenu(null));
        s.row("New empty card", "32 MB, writable", () -> go(() -> { String n = free("Empty card.img"); work("Creating a card...", false, () -> { CardBuilder.blank(new File(phone.cards(), n), 32); prefs.edit().putBoolean("rw:" + n, true).commit(); }, () -> swap(n, null)); }));
        if (card == null) return;
        s.row(writable(card) ? "Make the card read-only" : "Let the phone write to the card", writable(card) ? "It is writable now" : "It is read-only now", () -> write(card));
        s.row("Remove the MMC", title(card), () -> insert("")); details(s.about(), card, title(card), "");
    }
    private void pick() {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT); i.addCategory(Intent.CATEGORY_OPENABLE); i.setType("*/*"); leaveMenu();
            try { startActivityForResult(i, OPEN_CARD); } catch (ActivityNotFoundException e) { message("MMC", "This device has no file picker."); }
    }
    private File[] saved() { File[] all = phone.cards().listFiles((d, n) -> n.endsWith(".img")); if (all == null) return new File[0]; Arrays.sort(all); return all; }
    private static long megabytes(File... files) { long n = 0; for (File f : files) n += f.length(); return (n + 524288) / 1048576; }
    private static String title(File card) { return card.getName().replaceFirst("\\.img$", ""); }
    private static String kind(CardBuilder.Info i) { return i.unreadable ? "unreadable" : i.linux || i.linuxQd ? "Linux" : i.ecp ? "ECP game" : i.nokia ? "non-ECP game" : "ordinary card"; }
    private static String size(File card) { return megabytes(card) + " MB"; }
    /** The second line of a card in a list. What is on the card is remembered; one that is new or has changed is read beside this thread. */
    private void details(TextView line, File card, String before, String after) {
        line.setText(before + after); phone.facts.ask(card, i -> line.setText(before + ", " + kind(i) + (phone.gameMode() && phone.linuxOn(card.getName(), i) != null ? " on " + phone.linuxOn(card.getName(), i).type : "") + after));
    }
    /** The saved cards, one radio button each; the list scrolls between the title and the two bars. */
    private void savedMenu(String picked) {
        File[] cards = saved(); File now = phone.card(); String in = now == null ? "" : now.getName(), chosen = picked == null ? in : picked; File one = null;
        Sheet s = page("Saved cards", this::cardMenu).radio("No card", "The slot is empty", chosen.isEmpty(), () -> savedMenu(""));
        for (File c : cards) { if (c.getName().equals(chosen)) one = c; s.radio(title(c), size(c), c.getName().equals(chosen), () -> savedMenu(c.getName())); details(s.about(), c, size(c), (writable(c) ? ", R/W" : ", R/O") + (c.equals(now) ? ", in the phone" : "")); }
        File f = one; boolean same = chosen.equals(in);
        s.bar(f == null && !same ? "Remove the MMC" : same ? "In the phone" : "Put it into the phone", f == null ? "No card" : title(f), false, same ? null : () -> insert(chosen));
        s.bar("Delete", f == null ? "Choose a card first" : title(f), true, f == null ? null : () -> delete(f, f.equals(now)));
    }
    /** Cards saved by earlier builds under a name without its apostrophe. */
    private void rename() {
        for (File card : saved()) {
            String name = CardBuilder.apostrophe(card.getName()); if (!name.equals(card.getName())) rename(card, name);
        }
    }
    /** A card under another name, with all that belongs to it. */
    private boolean rename(File card, String name) {
            String old = card.getName(); if (new File(phone.cards(), name).exists() || !card.renameTo(new File(phone.cards(), name))) return false;
            File[] own = phone.cards().listFiles((x, n) -> n.startsWith(old + ".")); if (own != null) for (File f : own) f.renameTo(new File(phone.cards(), name + f.getName().substring(old.length())));
            SharedPreferences.Editor e = prefs.edit();
            for (String k : new String[]{"rw:", "ready:", "qd:"}) if (prefs.contains(k + old)) e.putBoolean(k + name, prefs.getBoolean(k + old, false)).remove(k + old);
            if (old.equals(prefs.getString("card", ""))) e.putString("card", name);
            e.commit(); phone.facts.move(old, name); return true;
    }
    /** What can be done with a game in the list: hold it. */
    private void options(File card) { phone.facts.ask(card, is -> { if (sheet != null && !busy) options(card, is); }); }
    private void options(File card, CardBuilder.Info is) {
        boolean rw = writable(card); List<String> items = new ArrayList<>(Arrays.asList("Rename", rw ? "Make read-only" : "Make writable", "Export", "Delete"));
        boolean both = is.linux && is.linuxQd && phone.gameMode(), qd = prefs.getBoolean("qd:" + card.getName(), false); if (both) items.add(qd ? "Start on the first N-Gage (NEM-4)" : "Start on the N-Gage QD (RH-29)");
        new Prompt(this).setTitle(title(card)).setItems(items.toArray(new String[0]), (d, i) -> {
            if (i == 4) { prefs.edit().putBoolean("qd:" + card.getName(), !qd).commit(); gameMenu(); return; }
            if (i == 0) name(card, title(card)); else if (i == 1) write(card); else if (i == 2) exportCard(card); else delete(card, false);
        }).setNegativeButton("Cancel", null).show();
    }
    /** Save the actual virtual MMC through Android's Storage Access Framework. */
    private void exportCard(File card) {
        if (busy || exportName != null) return;
        if (!card.isFile()) { message("Export card", "The card is no longer in the game list."); return; }
        exportName = card.getName();
        Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE); i.setType("application/octet-stream");
        i.putExtra(Intent.EXTRA_TITLE, exportName);
        leaveMenu();
        try { startActivityForResult(i, EXPORT_CARD); }
        catch (ActivityNotFoundException | SecurityException e) {
            exportName = null; games(); message("Export card", "The file picker could not be opened.");
        }
    }
    private void saveExport(String name, Uri to) {
        exporting = true; doing("Exporting card..."); leaveMenu();
        Context context = getApplicationContext();
        new Thread(() -> {
            String problem = null;
            try (FileInputStream in = phone.openCardForExport(name)) {
                try (OutputStream out = context.getContentResolver().openOutputStream(to, "wt")) {
                    if (out == null) throw new IOException("The destination cannot be written.");
                    CardExport.copy(in, out);
                }
            } catch (IOException | RuntimeException | OutOfMemoryError e) {
                problem = e.getMessage() == null ? e.toString() : e.getMessage();
                // ACTION_CREATE_DOCUMENT creates a new document; remove only this incomplete export.
                boolean removed = false;
                try { removed = android.provider.DocumentsContract.deleteDocument(context.getContentResolver(), to); }
                catch (IOException | RuntimeException ignored) { }
                if (!removed) problem += "\n\nAn incomplete export may remain at the chosen location.";
            }
            String failure = problem;
            ui.post(() -> {
                exporting = false; busy = false; doing = null;
                MainActivity a = at(); if (a.isFinishing() || a.isDestroyed()) return;
                a.idle(); a.games();
                if (failure == null) a.toast("Card exported: " + name);
                else a.message("Export card", failure);
            });
        }, "card-export").start();
    }
    private void name(File card, String now) {
        EditText e = new EditText(this); e.setSingleLine(); e.setText(now); e.selectAll(); e.setInputType(android.text.InputType.TYPE_CLASS_TEXT | android.text.InputType.TYPE_TEXT_FLAG_CAP_WORDS | android.text.InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        FrameLayout f = new FrameLayout(this); f.setPadding(dp(20), dp(8), dp(20), 0); f.addView(e);
        AlertDialog d = new Prompt(this).setTitle("Rename").setView(f).setNegativeButton("Cancel", null).setPositiveButton("Rename", null).create();
        d.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_VISIBLE | WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE); d.show(); e.requestFocus();
        e.setImeOptions(android.view.inputmethod.EditorInfo.IME_ACTION_DONE); e.setOnEditorActionListener((v, k, x) -> { if (x == null || x.getAction() == KeyEvent.ACTION_DOWN) d.getButton(AlertDialog.BUTTON_POSITIVE).performClick(); return true; });
        d.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v -> { // stays open for as long as the name will not do
            String n = e.getText().toString().replaceAll("[\\p{Cntrl}/\\\\]", " ").trim().replaceAll("\\s+", " ");
            if (n.equals(title(card))) { d.dismiss(); return; }
            if (n.isEmpty() || n.startsWith(".")) e.setError("Enter a name"); else if (n.getBytes(java.nio.charset.StandardCharsets.UTF_8).length > 180) e.setError("This name is too long");
            else if (new File(phone.cards(), n + ".img").exists()) e.setError("Another game has this name"); else if (!rename(card, n + ".img")) e.setError("This name cannot be used");
            else { d.dismiss(); gameMenu(); }
        });
    }
    private void delete(File card, boolean in) {
        Runnable gone = () -> {
            card.delete(); File[] own = phone.cards().listFiles((x, n) -> n.startsWith(card.getName() + ".")); if (own != null) for (File f : own) f.delete();
            prefs.edit().remove("rw:" + card.getName()).remove("ready:" + card.getName()).remove("qd:" + card.getName()).apply(); phone.facts.forget(card.getName()); toast(title(card) + " deleted");
        };
        new Prompt(this).setTitle("Delete " + title(card) + "?").setMessage("The saved card and everything the phone wrote to it will be removed from this app. The file you opened it from stays, and so do games saved on the phone.").setNegativeButton("Cancel", null)
            .setPositiveButton("Delete", (d, w) -> { if (in) go(() -> swap("", gone)); else { gone.run(); if (phone.gameMode()) gameMenu(); else if (saved().length > 0) savedMenu(null); else cardMenu(); } }).show();
    }
    private String free(String name) { String n = name; for (int i = 2; new File(phone.cards(), n).exists(); i++) n = name.replaceFirst("\\.img$", " " + i + ".img"); return n; }
    private void insert(String name) { go(() -> swap(name, null)); }
    private void write(File card) {
        boolean now = writable(card); Runnable change = phone.gameMode() ? () -> { prefs.edit().putBoolean("rw:" + card.getName(), !now).commit(); gameMenu(); } : () -> go(() -> { prefs.edit().putBoolean("rw:" + card.getName(), !now).commit(); swap(card.getName(), null, () -> prefs.edit().putBoolean("rw:" + card.getName(), now).commit()); });
        if (now) change.run(); else phone.facts.ask(card, i -> { if (i.ecp) protectedGame(change); else change.run(); });
    }
    private void protectedGame(Runnable change) {
        new Prompt(this).setTitle("Copy-protected game").setMessage("This game expects a read-only card. With a writable one it can damage its own files.\n\nKeeping the card read-only is recommended. Your progress is saved on the phone, not on the card.")
            .setPositiveButton("Keep read-only", null).setNegativeButton("Make it writable", (d, w) -> change.run()).show();
    }
    private void erase() {
        new Prompt(this).setTitle(phone.gameMode() ? "Reset the N-Gage QD?" : "Replace the phone's memory?").setMessage("The phone starts again with a new memory. Contacts, messages, settings, applications and saved games on it are lost. Memory cards stay, and so do the games in this app.").setNegativeButton("Cancel", null)
            .setPositiveButton(phone.gameMode() ? "Reset" : "Replace", (d, w) -> go(() -> work("Replacing the memory...", true, phone::renew, null))).show();
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        if (request == EXPORT_CARD) {
            String name = exportName; exportName = null;
            if (result == RESULT_OK && data != null && data.getData() != null) saveExport(name, data.getData());
            else games();
            return;
        }
        if (request == SAVE_LOG && result == RESULT_OK && data != null && data.getData() != null) { saveLog(data.getData()); return; }
        if (request != OPEN_CARD || result != RESULT_OK || data == null || data.getData() == null) return;
        if (busy) return; leaveMenu(); Uri uri = data.getData(); String name = "game.zip";
        try (Cursor c = getContentResolver().query(uri, new String[]{OpenableColumns.DISPLAY_NAME}, null, null, null)) { if (c != null && c.moveToFirst() && c.getString(0) != null) name = c.getString(0); } catch (RuntimeException ignored) { }
        String card = free(CardBuilder.cardName(name)); CardBuilder.Info[] info = new CardBuilder.Info[1];
        work("Preparing the card...", false, () -> {
            File temp = new File(getCacheDir(), "opened"), out = new File(phone.cards(), card);
            try {
                try (InputStream in = getContentResolver().openInputStream(uri)) { if (in == null) throw new IOException("The file cannot be opened."); CardBuilder.copy(in, temp); }
                byte[] head = new byte[2]; try (InputStream in = new FileInputStream(temp)) { if (in.read(head) != 2) throw new IOException("The file is empty."); }
                if (head[0] == 'P' && head[1] == 'K') info[0] = CardBuilder.fromZip(temp, out);
                else { info[0] = CardBuilder.inspect(temp); try (InputStream in = new FileInputStream(temp)) { CardBuilder.copy(in, out); } }
            } catch (IOException | RuntimeException e) { out.delete(); throw e; } finally { temp.delete(); }
            CardBuilder.Info is = CardBuilder.inspect(out); info[0].linux = is.linux; info[0].linuxQd = is.linuxQd;
            phone.facts.keep(out, Facts.stamp(out), info[0]); prefs.edit().putBoolean("rw:" + card, !info[0].readOnly()).commit(); // only a card of one's own is writable
        }, () -> swap(card, phone.gameMode() ? null : () -> toast(info[0].mib + " MB, " + kind(info[0]) + (info[0].files > 0 ? ", " + info[0].files + " files" : "") + (info[0].readOnly() ? ", read-only" : ", writable"))));
    }
}
