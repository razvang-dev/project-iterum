package org.iterum.ngage;

import android.content.Context;
import android.graphics.*;
import android.util.SparseArray;
import android.view.*;

/** The phone's keys: directions under the left thumb, numbers under the right,
 *  the other keys in a row below. Any number of keys at a time. A thumb that
 *  starts on the directions stays on them however far it slides, so it never
 *  ends a game by reaching the row below; the same goes for the numbers. Between
 *  two directions it holds both. */
final class KeypadView extends View {
    interface Listener { void key(String name, boolean down); }
    private static final class Key { final String name, label, small; final float row, rows; final int col, span; final RectF at = new RectF(); int fingers;
        Key(String n, String l, String s, float r, float h, int c, int w) { name = n; label = l; small = s; row = r; rows = h; col = c; span = w; } }
    static final int ROWS = 6; private static final int COLS = 6;
    private static final float PAD = 4 / 3f; // the directions take the height of the four rows of numbers
    private static Key number(String name, String label, String small, int row, int col) { return new Key(name, label, small, row, 1, col, 1); }
    private static Key other(String name, String label, int col) { return new Key(name, label, null, 5, 1, col, 1); }
    private static final Key UP = new Key("up", "\u25b2", null, 1, PAD, 1, 1), LEFT = new Key("left", "\u25c0", null, 1 + PAD, PAD, 0, 1), OK = new Key("select", "OK", null, 1 + PAD, PAD, 1, 1),
        RIGHT = new Key("right", "\u25b6", null, 1 + PAD, PAD, 2, 1), DOWN = new Key("down", "\u25bc", null, 1 + 2 * PAD, PAD, 1, 1);
    private static final Key[] KEYS = {
        new Key("lsk", "Left Soft Key", null, 0, 1, 0, 3), new Key("rsk", "Right Soft Key", null, 0, 1, 3, 3), UP, LEFT, OK, RIGHT, DOWN,
        number("1", "1", "", 1, 3), number("2", "2", "abc", 1, 4), number("3", "3", "def", 1, 5),
        number("4", "4", "ghi", 2, 3), number("5", "5", "jkl", 2, 4), number("6", "6", "mno", 2, 5),
        number("7", "7", "pqrs", 3, 3), number("8", "8", "tuv", 3, 4), number("9", "9", "wxyz", 3, 5),
        number("star", "*", "+", 4, 3), number("0", "0", "", 4, 4), number("hash", "#", "", 4, 5),
        other("power", "Power", 0), other("menu", "Menu", 1), other("clear", "C", 2), other("edit", "Edit", 3), other("send", "Call", 4), other("end", "End", 5)};
    static final String[] NAMES = new String[KEYS.length];
    static { for (int i = 0; i < KEYS.length; i++) NAMES[i] = KEYS[i].name; }
    private static final Key[] NONE = {};
    private final SparseArray<Key[]> fingers = new SparseArray<>(); private final SparseArray<RectF> areas = new SparseArray<>();
    private final RectF pad = new RectF(), numbers = new RectF();
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Listener listener; boolean vibrate = true;

    KeypadView(Context c, Listener l) { super(c); listener = l; text.setTextAlign(Paint.Align.CENTER); setContentDescription("Phone keypad"); }
    /** Room between the left and the right keys: the picture's place when the display is wide, 0 for the usual gap. */
    void middle(int room) { if (room != this.room) { this.room = room; place(getWidth(), getHeight()); } }
    private int room;
    @Override protected void onSizeChanged(int w, int h, int ow, int oh) { place(w, h); }
    private void place(int w, int h) {
        float gap = getResources().getDisplayMetrics().density * 3, middle = room > 0 ? room : gap * 3, ch = h / (float) ROWS;
        for (Key k : KEYS) {
            float cw = (w - middle) / COLS, x = k.col * cw + (k.col >= 3 ? middle : 0);
            float row = room == 0 ? k.row : k.row == 0 ? ROWS - 1 : k.row - 1; // held sideways the soft keys are at the bottom, beside their words
            k.at.set(x + gap, row * ch + gap, x + k.span * cw - gap, (row + k.rows) * ch - gap);
        }
        pad.set(LEFT.at.left, UP.at.top, RIGHT.at.right, DOWN.at.bottom); numbers.setEmpty();
        for (Key k : KEYS) if (k.small != null) numbers.union(k.at); invalidate();
    }
    /** What a finger holds, inside the area where it came down. */
    private Key[] slide(int finger, float x, float y) {
        RectF a = areas.get(finger); if (a == null) return fingers.get(finger, NONE);
        return find(Math.max(a.left, Math.min(a.right, x)), Math.max(a.top, Math.min(a.bottom, y)));
    }
    private void touch(int finger, float x, float y) {
        if (pad.contains(x, y)) areas.put(finger, pad); else if (numbers.contains(x, y)) areas.put(finger, numbers); else areas.remove(finger);
        set(finger, find(x, y));
    }
    /** One solid cross with a round OK key set into its middle. */
    private void directions(Canvas c, float d, float r) {
        Path cross = new Path(), across = new Path(); RectF m = OK.at;
        cross.addRoundRect(m.left, UP.at.top, m.right, DOWN.at.bottom, r, r, Path.Direction.CW);
        across.addRoundRect(LEFT.at.left, m.top, RIGHT.at.right, m.bottom, r, r, Path.Direction.CW); cross.op(across, Path.Op.UNION);
        fill.setColor(Look.RAISED); c.drawPath(cross, fill);
        float x = m.centerX(), y = m.centerY(), s = Math.min(m.width(), m.height()), a = s * .13f;
        for (Key k : new Key[]{UP, LEFT, RIGHT, DOWN}) {
            boolean down = k.fingers > 0; int dx = k == LEFT ? -1 : k == RIGHT ? 1 : 0, dy = k == UP ? -1 : k == DOWN ? 1 : 0;
            if (down) { // this arm, up to the middle
                Path arm = new Path(); arm.addRect(dx > 0 ? m.right : k.at.left, dy > 0 ? m.bottom : k.at.top, dx < 0 ? m.left : k.at.right, dy < 0 ? m.top : k.at.bottom, Path.Direction.CW);
                arm.op(cross, Path.Op.INTERSECT); fill.setColor(Look.AMBER); c.drawPath(arm, fill);
            }
            float ax = k.at.centerX(), ay = k.at.centerY(); Path t = new Path(); // the arrow: its tip, then the two corners behind
            t.moveTo(ax + dx * a, ay + dy * a); t.lineTo(ax - dx * a * .7f + dy * a * 1.15f, ay - dy * a * .7f + dx * a * 1.15f); t.lineTo(ax - dx * a * .7f - dy * a * 1.15f, ay - dy * a * .7f - dx * a * 1.15f); t.close();
            fill.setColor(down ? Look.BACK : Look.TEXT); fill.setStyle(Paint.Style.FILL_AND_STROKE); fill.setStrokeWidth(2.5f * d); fill.setStrokeJoin(Paint.Join.ROUND); c.drawPath(t, fill); fill.setStyle(Paint.Style.FILL);
        }
        boolean ok = OK.fingers > 0; fill.setColor(Look.BACK); c.drawCircle(x, y, s * .43f, fill);
        fill.setColor(ok ? Look.AMBER : Look.BUTTON); c.drawCircle(x, y, s * .43f - 2.5f * d, fill);
        text.setColor(ok ? Look.BACK : Look.TEXT); text.setFakeBoldText(false); text.setTextSize(Math.min(s * .28f, 16 * d)); c.drawText(OK.label, x, y + text.getTextSize() * .36f, text);
    }
    @Override protected void onDraw(Canvas c) {
        float d = getResources().getDisplayMetrics().density, r = 15 * d;
        directions(c, d, r);
        for (Key k : KEYS) {
            if (k.rows > 1) continue;
            boolean number = k.small != null, game = k.name.equals("5") || k.name.equals("7"), down = k.fingers > 0; // the N-Gage's red game keys
            fill.setColor(down ? Look.AMBER : game ? Look.RED : Look.BUTTON);
            c.drawRoundRect(k.at, r, r, fill);
            text.setColor(down ? Look.BACK : k.name.equals("send") ? 0xffa9d977 : k.name.equals("end") || k.name.equals("power") ? 0xfff0787c : Look.TEXT);
            float h = k.at.height(), big = Math.min(h * (number ? .42f : .38f), number ? 24 * d : 16 * d);
            text.setTextSize(big); text.setFakeBoldText(number);
            boolean two = number && !k.small.isEmpty();
            c.drawText(k.label, k.at.centerX(), k.at.centerY() + big * .36f - (two ? h * .12f : 0), text);
            if (two) { text.setFakeBoldText(false); text.setTextSize(Math.min(h * .23f, 11 * d)); text.setColor(down ? Look.BACK : game ? 0xffe6c6c4 : Look.QUIET); c.drawText(k.small, k.at.centerX(), k.at.bottom - h * .13f, text); }
        }
    }
    private Key[] find(float x, float y) {
        if (x < UP.at.left && x >= 0 || x > UP.at.right && x <= RIGHT.at.right) { // the corners of the directions
            Key side = x < UP.at.left ? LEFT : RIGHT;
            if (y >= UP.at.top && y < side.at.top) return new Key[]{UP, side};
            if (y > side.at.bottom && y <= DOWN.at.bottom) return new Key[]{DOWN, side};
        }
        Key best = null; float least = Float.MAX_VALUE; // the nearest key: gaps belong to their neighbours
        for (Key k : KEYS) {
            float dx = Math.max(0, Math.max(k.at.left - x, x - k.at.right)), dy = Math.max(0, Math.max(k.at.top - y, y - k.at.bottom)), q = dx * dx + dy * dy;
            if (q < least) { least = q; best = k; }
        }
        float limit = 14 * getResources().getDisplayMetrics().density; return least <= limit * limit ? new Key[]{best} : NONE;
    }
    private static boolean has(Key[] all, Key k) { for (Key x : all) if (x == k) return true; return false; }
    private void set(int finger, Key[] now) {
        Key[] old = fingers.get(finger, NONE); boolean pressed = false, changed = false;
        for (Key k : old) if (!has(now, k)) { changed = true; if (--k.fingers == 0) listener.key(k.name, false); }
        for (Key k : now) if (!has(old, k)) { changed = true; if (k.fingers++ == 0) { listener.key(k.name, true); pressed = true; } }
        if (now.length == 0) fingers.remove(finger); else fingers.put(finger, now);
        if (pressed && vibrate) performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP, HapticFeedbackConstants.FLAG_IGNORE_VIEW_SETTING);
        if (changed) invalidate();
    }
    void releaseAll() { for (int i = fingers.size() - 1; i >= 0; i--) set(fingers.keyAt(i), NONE); }
    @Override public boolean onTouchEvent(MotionEvent e) {
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN: releaseAll(); // fall through
            case MotionEvent.ACTION_POINTER_DOWN: { int i = e.getActionIndex(); touch(e.getPointerId(i), e.getX(i), e.getY(i)); return true; }
            case MotionEvent.ACTION_MOVE: for (int i = 0; i < e.getPointerCount(); i++) set(e.getPointerId(i), slide(e.getPointerId(i), e.getX(i), e.getY(i))); return true;
            case MotionEvent.ACTION_POINTER_UP: set(e.getPointerId(e.getActionIndex()), NONE); return true;
            case MotionEvent.ACTION_UP: case MotionEvent.ACTION_CANCEL: releaseAll(); return true;
        }
        return false;
    }
}
