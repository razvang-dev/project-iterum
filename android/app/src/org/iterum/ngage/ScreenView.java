package org.iterum.ngage;

import android.content.Context;
import android.graphics.*;
import android.view.View;

/** The phone's 176 x 208 picture, always in its own proportions, and the line
 *  below it: speed and pictures per second, or why the phone is off. */
final class ScreenView extends View {
    static final int W = 176, H = 208;
    private final int[] colours = new int[W * H];
    private final Bitmap picture = Bitmap.createBitmap(W, H, Bitmap.Config.ARGB_8888);
    private final Paint sharp = new Paint(), smooth = new Paint(Paint.FILTER_BITMAP_FLAG), text = new Paint(Paint.ANTI_ALIAS_FLAG), black = new Paint(), shade = new Paint();
    private final RectF at = new RectF(); private Bitmap grid; private volatile byte[] last; private volatile boolean dark = true; // nothing is lit in a phone that is off
    private String status, speed; volatile String filter = "smooth-lcd";

    /** RazvanG's N-Gage LCD filter at its usual strengths: tone 40 and grid 60. The
     *  colours are worked out once for all 4,096 (DisplayFilter_ApplyLCDEx). */
    private static final int TONE = 40, GRID = 60;
    static final int[] PLAIN = new int[4096], TONED = new int[4096];
    static {
        int[] lut = new int[256];
        for (int c = 0; c < 256; c++) lut[c] = (int) (c + TONE / 100.0 * (8.0 + 230.0 * Math.pow(c / 255.0, 0.91) - c) + 0.5);
        int mix = TONE * 15 / 100;
        for (int c = 0; c < 4096; c++) {
            int r = (c >> 8) * 17, g = (c >> 4 & 15) * 17, b = (c & 15) * 17; PLAIN[c] = 0xff000000 | r << 16 | g << 8 | b;
            r = lut[r]; g = lut[g]; b = lut[b]; int grey = (77 * r + 150 * g + 29 * b + 128) >> 8;
            r += (grey - r) * mix / 100; g += (grey - g) * mix / 100; b += (grey - b) * mix / 100; TONED[c] = 0xff000000 | r << 16 | g << 8 | b;
        }
    }
    private boolean lcd() { return filter.endsWith("lcd"); }

    private volatile String phone = "";
    void model(Model m) { phone = "Model: " + m.type + "\nFW: " + m.version; postInvalidate(); }

    ScreenView(Context c) { super(c); text.setColor(Look.TEXT); text.setTextAlign(Paint.Align.CENTER); setContentDescription("Phone screen"); }
    /** Called on the phone's thread. */
    void frame(byte[] p) {
        synchronized (colours) {
            if (p != last) { if (last == null) last = new byte[p.length]; System.arraycopy(p, 0, last, 0, p.length); }
            int[] map = lcd() ? TONED : PLAIN;
            for (int i = 0; i < colours.length; i++) colours[i] = map[p[2 * i] & 255 | (p[2 * i + 1] & 15) << 8];
        }
        dark = false; postInvalidateOnAnimation();
    }
    /** Dims a picture that stands still while a card changes. */
    void veil(boolean on) { veil = on; postInvalidate(); }
    private volatile boolean veil;
    void status(String s) { status = s; postInvalidate(); }
    void speed(String s) { speed = s; postInvalidate(); }
    void filter(String f) { filter = f; if (last != null && !dark) frame(last); }
    void off() { dark = true; speed = null; postInvalidate(); }
    /** A whole number of screen pixels for each of the phone's, so that all are the
     *  same size, unless the picture would lose more than a tenth of what fits. */
    static float scale(float fits) { float whole = (float) Math.floor(fits + .001f); return whole >= 1 && whole >= fits * .9f ? whole : fits; }
    @Override protected void onSizeChanged(int w, int h, int ow, int oh) {
        float line = strip(), above = line; h -= Math.round(line + above); float k = scale(Math.min(w / (float) W, h / (float) H)), dw = W * k, dh = H * k;
        int left = Math.round((w - dw) / 2), top = Math.round(above + (h - dh) / 2); at.set(left, top, left + Math.round(dw), top + Math.round(dh)); grid = null; text.setTextSize(Math.min(line * .62f, w / 30f));
    }
    /** A line above the picture too, the same as the one below it, so that it sits in the middle. */
    void header(String line) { if (!line.equals(header)) { header = line; postInvalidate(); } }
    private String header = "";
    float strip() { return 20 * getResources().getDisplayMetrics().density; }
    /** The shading at the edge of each of the phone's pixels, a third of a pixel
     *  wide as at the desktop's 3x size, and darker where two edges cross. */
    private Bitmap grid() {
        if (grid != null || at.width() < W * 2) return grid;
        int w = Math.round(at.width()), h = Math.round(at.height()), line = Math.max(1, Math.round(w / (float) W / 3)); grid = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
        Canvas c = new Canvas(grid); Paint p = new Paint(); p.setXfermode(new PorterDuffXfermode(PorterDuff.Mode.SRC));
        p.setColor(62 * GRID / 100 << 24);
        for (int x = 0; x < W; x++) { int l = Math.round(x * w / (float) W); c.drawRect(l, 0, l + line, h, p); }
        for (int y = 0; y < H; y++) { int t = Math.round(y * h / (float) H); c.drawRect(0, t, w, t + line, p); }
        p.setColor(85 * GRID / 100 << 24);
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { int l = Math.round(x * w / (float) W), t = Math.round(y * h / (float) H); c.drawRect(l, t, l + line, t + line, p); }
        return grid;
    }
    @Override protected void onDraw(Canvas c) {
                if (dark) c.drawRect(at, black);
        else { synchronized (colours) { picture.setPixels(colours, 0, W, 0, 0, W, H); }
        c.drawBitmap(picture, null, at, filter.startsWith("smooth") ? smooth : sharp);
        if (lcd() && grid() != null) c.drawBitmap(grid, at.left, at.top, null);
        if (veil) { shade.setColor(0x99000000); c.drawRect(at, shade); } }
        float y = at.bottom + strip() / 2 + text.getTextSize() * .36f; String s = speed;
        text.setColor(Look.QUIET); fit(c, header, at.top - strip() / 2 + text.getTextSize() * .36f);
        if (status != null) { text.setColor(Look.QUIET); fit(c, status, y); }
        else { // equal gaps, worked out for the usual widths so that nothing moves with the numbers
            text.setColor(Look.QUIET); text.setTextAlign(Paint.Align.LEFT);
            String[] items = (phone + (s == null ? "" : "\n" + s)).split("\n"), usual = {"Model: RH-29", "FW: 4.10", "Performance: 100%", "FPS: 60"};
            float free = getWidth(), x = 0; for (int i = 0; i < items.length; i++) free -= text.measureText(usual[i]);
            for (int i = 0; i < items.length; i++) { x += free / (items.length + 1); c.drawText(items[i], x, y, text); x += text.measureText(usual[i]); }
            text.setTextAlign(Paint.Align.CENTER);
        }
    }
    private void fit(Canvas c, String t, float y) {
        float s = text.getTextSize(), w = text.measureText(t); if (w > getWidth() * .94f) text.setTextSize(s * getWidth() * .94f / w);
        c.drawText(t, at.centerX(), y, text); text.setTextSize(s);
    }
}
