package org.iterum.ngage;

import android.content.Context;
import android.os.SystemClock;
import android.text.Layout;
import android.widget.TextView;

/** A name on one line. One that is too long rests, slides to its end, rests, and
 *  is back at its beginning, like a title in a music player. */
final class Ticker extends TextView implements Runnable {
    private static final long START = 2000, END = 1200;
    private long since;
    Ticker(Context c) { super(c); setSingleLine(); setEllipsize(null); setHorizontallyScrolling(true); setHorizontalFadingEdgeEnabled(true); setFadingEdgeLength(Math.round(18 * c.getResources().getDisplayMetrics().density)); }
    /** How much of it is out of view. */
    private int beyond() { Layout l = getLayout(); return l == null ? 0 : (int) Math.ceil(l.getLineWidth(0)) - (getWidth() - getPaddingLeft() - getPaddingRight()); }
    @Override protected void onAttachedToWindow() { super.onAttachedToWindow(); since = 0; postOnAnimation(this); }
    @Override protected void onDetachedFromWindow() { removeCallbacks(this); super.onDetachedFromWindow(); }
    @Override protected void onSizeChanged(int w, int h, int ow, int oh) { super.onSizeChanged(w, h, ow, oh); since = 0; removeCallbacks(this); postOnAnimation(this); }
    @Override public void run() {
        int far = beyond(); if (far <= 0) { scrollTo(0, 0); return; }
        long now = SystemClock.uptimeMillis(); if (since == 0) since = now;
        float dp = getResources().getDisplayMetrics().density; long there = Math.max(1, (long) (far / dp * 1000 / 38)), t = (now - since) % (START + there + END);
        float at; if (t < START) at = 0; else if ((t -= START) < there) at = t / (float) there; else at = 1;
        scrollTo(Math.round(far * at), 0); postOnAnimation(this);
    }
}
