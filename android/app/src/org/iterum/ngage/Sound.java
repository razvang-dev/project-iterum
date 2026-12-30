package org.iterum.ngage;

import android.media.*;

/** The phone's sound. A little is always kept in hand. If the phone falls behind
 *  real time its sound is stretched to match, so that it never breaks up. */
final class Sound {
    private static final int RATE = 48000, HAND = RATE * 60 / 1000, ROOM = RATE / 4;
    private final SpeakerFilter speaker = new SpeakerFilter();
    private AudioTrack track; private long written; private double at; private short before; private short[] out = new short[4096];

    private void open() {
        int min = AudioTrack.getMinBufferSize(RATE, AudioFormat.CHANNEL_OUT_MONO, AudioFormat.ENCODING_PCM_16BIT);
        AudioTrack t = new AudioTrack.Builder().setAudioAttributes(new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA).setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build())
            .setAudioFormat(new AudioFormat.Builder().setSampleRate(RATE).setChannelMask(AudioFormat.CHANNEL_OUT_MONO).setEncoding(AudioFormat.ENCODING_PCM_16BIT).build())
            .setBufferSizeInBytes(Math.max(min, 2 * ROOM)).setPerformanceMode(AudioTrack.PERFORMANCE_MODE_LOW_LATENCY).build();
        written = t.write(new short[HAND], 0, HAND, AudioTrack.WRITE_NON_BLOCKING); t.play(); track = t;
    }
    /** slow: how much longer than it should the phone takes, 1 when it keeps up. */
    void play(byte[] pcm, double slow, boolean authentic) {
        try {
            if (track == null) open();
            long hand = written - (track.getPlaybackHeadPosition() & 0xffffffffL);
            if (hand <= 0) { speaker.reset(); int n = track.write(new short[HAND], 0, HAND, AudioTrack.WRITE_NON_BLOCKING); if (n > 0) written += n; hand += Math.max(n, 0); }
            // Two clocks never agree exactly: half a percent either way holds the reserve steady.
            double stretch = Math.max(1, Math.min(1.5, slow)) * (1 + .005 * Math.max(-1, Math.min(1, (HAND - hand) / (double) HAND)));
            int n = resample(pcm, 1 / stretch); if (hand + n > ROOM) { speaker.reset(); return; }
            speaker.apply(out, n, authentic);
            int k = track.write(out, 0, n, AudioTrack.WRITE_NON_BLOCKING); if (k < 0) close(); else { written += k; if (k != n) speaker.reset(); }
        } catch (RuntimeException e) { close(); }
    }
    /** Straight lines between the samples; at is where in the input the next one falls. */
    int resample(byte[] pcm, double step) {
        int in = pcm.length / 2, n = 0; if (in == 0) return 0;
        if (out.length < in * 2 + 8) out = new short[in * 2 + 8];
        while (at < in && n < out.length) {
            int i = (int) at; double f = at - i; int a = i == 0 ? before : sample(pcm, i - 1), b = sample(pcm, i);
            out[n++] = (short) Math.round(a + (b - a) * f); at += step;
        }
        at -= in; before = (short) sample(pcm, in - 1); return n;
    }
    short[] result() { return out; }
    private static int sample(byte[] p, int i) { return (short) (p[2 * i] & 255 | p[2 * i + 1] << 8); }
    void close() { if (track != null) { try { track.release(); } catch (RuntimeException ignored) { } track = null; } at = 0; before = 0; speaker.reset(); }
}
