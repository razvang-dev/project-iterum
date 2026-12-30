package org.iterum.ngage;

import android.app.Dialog;
import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.Typeface;
import android.graphics.drawable.*;
import android.view.*;
import android.widget.*;

/** The settings pages, in the manner of RazvanG's Radio Time: a back key and a
 *  title above, rounded rows of two lines that scroll, and what matters most
 *  in a bar that stays below. */
final class Sheet extends Dialog {
    private LinearLayout rows, bars; private ScrollView scroll; private Runnable back; private String title;
    private int high, low; private boolean beside, first, closing; private TextView footer;
    void fit(int high, int low) { this.high = high; this.low = low; }
    /** Its red Back button is as high, and as far from the bottom, as the main screen's Exit. */
    Sheet(Context c, int high, int low) { super(c, c.getResources().getIdentifier("Phone", "style", c.getPackageName())); this.high = high; this.low = low; }
    private int dp(float v) { return Math.round(v * getContext().getResources().getDisplayMetrics().density); }
    private Drawable box(int colour) {
        GradientDrawable g = new GradientDrawable(); g.setColor(colour); g.setCornerRadius(dp(20));
        return new RippleDrawable(ColorStateList.valueOf(0x40f5b659), g, null);
    }
    private TextView words(CharSequence s, float size, int colour, boolean bold) {
        TextView t = new TextView(getContext()); t.setText(s); t.setTextSize(size); t.setTextColor(colour); if (bold) t.setTypeface(Typeface.DEFAULT_BOLD); return t;
    }
    private static LinearLayout.LayoutParams wide(int top) { LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(-1, -2); p.topMargin = top; return p; }

    private final java.util.Map<String, Integer> places = new java.util.HashMap<>();
    /** In Game Mode the red button is as large as the rows and bars above it. */
    boolean match; private int tall;
    /** A new page. One that has been open before comes back where it was. */
    Sheet page(String name, Runnable toBack) { return page(name, null, "Back", toBack, toBack); }
    /** One with a second line under its title, and no way back but what its red button says. */
    Sheet page(String name, String about, String last, Runnable act, Runnable toBack) {
        if (scroll != null) places.put(title, scroll.getScrollY()); Integer been = places.get(name); int y = been == null ? 0 : been; title = name; back = toBack; first = about != null;
        LinearLayout all = new LinearLayout(getContext()); all.setOrientation(LinearLayout.VERTICAL); all.setFitsSystemWindows(true); all.setBackgroundColor(Look.BACK);
        LinearLayout head = new LinearLayout(getContext()); head.setGravity(Gravity.CENTER_VERTICAL); head.setPadding(dp(20), dp(12), dp(20), dp(12));
        TextView key = words("\u2039", 26, Look.TEXT, false); key.setGravity(Gravity.CENTER); key.setIncludeFontPadding(false); key.setPadding(0, 0, 0, dp(4)); key.setBackground(box(Look.BUTTON)); key.setContentDescription("Back"); key.setOnClickListener(v -> back.run());
        if (about == null) head.addView(key, new LinearLayout.LayoutParams(dp(52), dp(52)));
        TextView t = words(name, 27, Look.TEXT, true); t.setSingleLine(); t.setEllipsize(android.text.TextUtils.TruncateAt.END); t.setPadding(about == null ? dp(16) : 0, 0, 0, 0);
        if (about == null) head.addView(t, new LinearLayout.LayoutParams(0, -2, 1));
        else { LinearLayout two = new LinearLayout(getContext()); two.setOrientation(LinearLayout.VERTICAL); two.addView(t); two.addView(words(about, 14, Look.AMBER, false)); head.addView(two, new LinearLayout.LayoutParams(0, -2, 1)); }
        all.addView(head, wide(0));
        scroll = new ScrollView(getContext()); scroll.setVerticalFadingEdgeEnabled(true); scroll.setVerticalScrollBarEnabled(false);
        rows = new LinearLayout(getContext()); rows.setOrientation(LinearLayout.VERTICAL); rows.setPadding(dp(20), 0, dp(20), dp(8)); scroll.addView(rows);
        all.addView(scroll, new LinearLayout.LayoutParams(-1, 0, 1));
        beside = getContext().getResources().getConfiguration().orientation == android.content.res.Configuration.ORIENTATION_LANDSCAPE;
        bars = new LinearLayout(getContext()); bars.setOrientation(beside ? LinearLayout.HORIZONTAL : LinearLayout.VERTICAL); bars.setPadding(dp(20), dp(4), dp(20), dp(6)); all.addView(bars, wide(0));
        TextView leave = footer = words(last, 17, Look.TEXT, false); leave.setGravity(Gravity.CENTER); GradientDrawable g = new GradientDrawable(); g.setColor(Look.RED); g.setCornerRadius(dp(match ? 20 : 18));
        leave.setBackground(new RippleDrawable(ColorStateList.valueOf(0x60f5b659), g, null)); leave.setOnClickListener(v -> act.run());
        tall = high; if (match) { View one = lines("X", "X", 0, 0, 0, false); one.measure(View.MeasureSpec.makeMeasureSpec(dp(300), View.MeasureSpec.EXACTLY), 0); tall = one.getMeasuredHeight(); bars.setPadding(dp(20), dp(4), dp(20), dp(5)); }
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(-1, tall); p.setMargins(dp(match ? 20 : 9), 0, dp(match ? 20 : 9), low); if (match) { leave.setTextSize(18); leave.setGravity(Gravity.CENTER_VERTICAL | Gravity.START); leave.setPadding(dp(20), 0, dp(16), 0); } // in line with the rows
        if (match && beside && about != null) { // held sideways: all in one line, to leave room for the games
            LinearLayout line = new LinearLayout(getContext()); all.removeView(bars); bars.setPadding(dp(20), dp(4), dp(5), 0); line.addView(bars, new LinearLayout.LayoutParams(0, -2, 2));
            LinearLayout.LayoutParams q = new LinearLayout.LayoutParams(0, tall, 1); q.setMargins(0, dp(4), dp(20), low); line.addView(leave, q); all.addView(line, wide(0));
        } else all.addView(leave, p);
        setContentView(all); ScrollView s = scroll; if (y > 0) s.post(() -> s.scrollTo(0, y));
        if (!isShowing()) show();
        return this;
    }
    private LinearLayout lines(String name, String about, int colour, int first, int second, boolean bold) {
        LinearLayout r = new LinearLayout(getContext()); r.setOrientation(LinearLayout.VERTICAL); r.setGravity(Gravity.CENTER_VERTICAL); r.setMinimumHeight(dp(54)); r.setPadding(dp(20), dp(6), dp(16), dp(7)); r.setBackground(box(colour));
        r.addView(words(name, 18, first, bold)); if (about != null) r.addView(words(about, 13.5f, second, false)); return r;
    }
    Sheet row(String name, String about, Runnable act) {
        LinearLayout r = lines(name, about, Look.BUTTON, Look.TEXT, Look.QUIET, false); r.setOnClickListener(v -> act.run()); rows.addView(r, wide(rows.getChildCount() == 0 ? 0 : dp(5))); return this;
    }
    /** A row that is as high as all others, whatever its name; a long one slides by. */
    Sheet slim(String name, String about, Runnable act) {
        row(name, about, act); LinearLayout r = (LinearLayout) rows.getChildAt(rows.getChildCount() - 1); TextView was = (TextView) r.getChildAt(0); Ticker t = new Ticker(getContext()); t.setTextSize(18); t.setTextColor(Look.TEXT); t.setText(name);
        r.removeView(was); r.addView(t, 0, new LinearLayout.LayoutParams(-1, -2)); TextView b = (TextView) r.getChildAt(1); b.setSingleLine(); b.setEllipsize(android.text.TextUtils.TruncateAt.END); return this;
    }
    /** The second line of the last row, for what is only found out later. */
    TextView about() { LinearLayout r = (LinearLayout) rows.getChildAt(rows.getChildCount() - 1); if (r.getChildAt(1) instanceof LinearLayout) r = (LinearLayout) r.getChildAt(1); return (TextView) r.getChildAt(1); }
    /** What the last row does when it is held. */
    Sheet held(Runnable act) { rows.getChildAt(rows.getChildCount() - 1).setOnLongClickListener(v -> { act.run(); return true; }); return this; }
    /** One of several; the chosen one has its button filled in. */
    Sheet radio(String name, String about, boolean on, Runnable act) {
        row(name, about, act); LinearLayout r = (LinearLayout) rows.getChildAt(rows.getChildCount() - 1); LinearLayout.LayoutParams p = (LinearLayout.LayoutParams) r.getLayoutParams(); Drawable d = r.getBackground();
        rows.removeView(r); r.setBackground(null); r.setOnClickListener(null); r.setClickable(false); r.setPadding(dp(12), dp(6), dp(16), dp(7));
        LinearLayout both = new LinearLayout(getContext()); both.setGravity(Gravity.CENTER_VERTICAL); both.setBackground(d); both.setPadding(dp(14), 0, 0, 0); both.setOnClickListener(v -> act.run());
        RadioButton b = new RadioButton(getContext()); b.setChecked(on); b.setClickable(false); b.setFocusable(false); b.setBackground(null); b.setMinWidth(0); b.setMinimumWidth(0);
        b.setButtonTintList(new ColorStateList(new int[][]{{android.R.attr.state_checked}, {}}, new int[]{Look.AMBER, Look.QUIET}));
        both.addView(b); both.addView(r, new LinearLayout.LayoutParams(0, -2, 1)); rows.addView(both, p);
        if (on) { ScrollView s = scroll; s.post(() -> { if (s.getScrollY() == 0 && both.getBottom() > s.getHeight()) s.scrollTo(0, both.getBottom() - s.getHeight() / 2); }); }
        return this;
    }
    /** Text to read. Nothing but a link in it answers to a finger. */
    Sheet text(CharSequence s) {
        TextView t = words(s, 15.5f, Look.TEXT, false); t.setLineSpacing(dp(3), 1); t.setPadding(dp(20), dp(16), dp(20), dp(16));
        GradientDrawable g = new GradientDrawable(); g.setColor(Look.BUTTON); g.setCornerRadius(dp(20)); t.setBackground(g);
        if (s instanceof android.text.Spanned && ((android.text.Spanned) s).getSpans(0, s.length(), android.text.style.ClickableSpan.class).length > 0) {
            t.setLinkTextColor(Look.AMBER); t.setHighlightColor(0); t.setMovementMethod(android.text.method.LinkMovementMethod.getInstance());
        }
        rows.addView(t, wide(rows.getChildCount() == 0 ? 0 : dp(5))); return this;
    }
    /** A settings row with the same title and description style, and an independent switch. */
    Sheet toggle(String name, String about, boolean on, java.util.function.Consumer<Boolean> act) {
        LinearLayout both = new LinearLayout(getContext()); both.setGravity(Gravity.CENTER_VERTICAL); both.setBackground(box(Look.BUTTON));
        LinearLayout label = lines(name, about, Look.BUTTON, Look.TEXT, Look.QUIET, false);
        label.setBackground(null); label.setPadding(dp(20), dp(6), dp(8), dp(7));
        Switch w = new Switch(getContext()); w.setChecked(on); w.setContentDescription(name); w.setPadding(0, 0, dp(16), 0); w.setMinHeight(dp(54));
        int[][] when = {{android.R.attr.state_checked}, {}}; w.setThumbTintList(new ColorStateList(when, new int[]{Look.AMBER, Look.QUIET})); w.setTrackTintList(new ColorStateList(when, new int[]{0x80f5b659, 0x809aa6b0}));
        both.addView(label, new LinearLayout.LayoutParams(0, -2, 1)); both.addView(w, new LinearLayout.LayoutParams(-2, -2));
        both.setOnClickListener(v -> w.setChecked(!w.isChecked()));
        w.setOnCheckedChangeListener((v, now) -> act.accept(now));
        rows.addView(both, wide(rows.getChildCount() == 0 ? 0 : dp(5))); return this;
    }
    /** Lines of a machine, straight on the page, with the last ones in view. */
    TextView record() {
        TextView t = words("", 13, Look.TEXT, false); t.setTypeface(Typeface.MONOSPACE); t.setLineSpacing(dp(2), 1); rows.addView(t, wide(dp(20))); return t;
    }
    boolean atEnd() { return scroll.getScrollY() + scroll.getHeight() >= rows.getHeight() - dp(24); }
    void toEnd() { ScrollView s = scroll; s.post(() -> s.scrollTo(0, Math.max(0, s.getChildAt(0).getHeight() - s.getHeight()))); }
    /** Another colour for the last bar. */
    Sheet in(int colour) { bars.getChildAt(bars.getChildCount() - 1).setBackground(box(colour)); return this; }
    Sheet bar(String name, String about, boolean red, Runnable act) {
        LinearLayout r = lines(name, about, act == null ? Look.BUTTON : Look.RAISED, act == null ? Look.QUIET : red ? 0xfff0787c : Look.TEXT, Look.QUIET, false);
        if (act != null) r.setOnClickListener(v -> act.run()); for (int i = 0; i < r.getChildCount(); i++) { ((TextView) r.getChildAt(i)).setSingleLine(); ((TextView) r.getChildAt(i)).setEllipsize(android.text.TextUtils.TruncateAt.END); }
        LinearLayout.LayoutParams p = wide(beside || bars.getChildCount() == 0 ? 0 : dp(5)); if (beside) { p.width = 0; p.weight = 1; if (bars.getChildCount() > 0) p.leftMargin = dp(5); }
        if (match) p.height = tall; bars.addView(r, p); return this;
    }
    /** The list of games stands differently when the device is turned. */
    boolean turned(boolean wide) { return isShowing() && first && wide != beside; }
    /** Lock the visible page until the activity has finished saving and exits. */
    void closing() {
        closing = true;
        setCancelable(false);
        footer.setText("Saving...");
        getWindow().setWindowAnimations(0);
        // No card or settings action may run while the phone is shutting down.
        getWindow().getDecorView().setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS);
    }
    @Override public boolean dispatchTouchEvent(MotionEvent event) { return closing || super.dispatchTouchEvent(event); }
    @Override public boolean dispatchKeyEvent(KeyEvent event) { return closing || super.dispatchKeyEvent(event); }
    @Override public void onBackPressed() { if (closing) return; if (back != null) back.run(); else dismiss(); }
}
