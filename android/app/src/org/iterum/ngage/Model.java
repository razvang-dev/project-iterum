package org.iterum.ngage;

import android.content.SharedPreferences;

/** The phones in this app. Each has its own firmware and its own memory. */
enum Model {
    QD("rh29", "RH-29", "4.10", "N-Gage QD (RH-29)", "Firmware 4.10, 9 Sep 2004", "RH2941.0C1", "RH2941.026", null, "game", "rh29/486c7eaa08396786", true),
    CLASSIC("nem4", "NEM-4", "4.03", "N-Gage (NEM-4)", "Firmware 4.03, 26 Nov 2003", "nem440.3c1", "nem440.ppm", "E403A400H450.USB", "phone-nem4", "nem4/5cdc3087d645cb79", false);

    final String board, type, version, name, firmware, mcu, ppm, audio, seed, memory;
    /** Whether a card can be changed while the phone is on. The NEM-4 has its slot under the battery. */
    final boolean swaps;
    Model(String b, String t, String v, String n, String f, String m, String p, String a, String s, String d, boolean w) { board = b; type = t; version = v; name = n; firmware = f; mcu = m; ppm = p; audio = a; seed = s; memory = d; swaps = w; }
    String seeded() { return this == QD ? "seeded" : "seeded:" + board; }
    static Model of(SharedPreferences p) { String b = p.getString("model", QD.board); for (Model m : values()) if (m.board.equals(b)) return m; return QD; }
}
