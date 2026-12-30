package org.iterum.ngage;

import java.util.*;

/** Hands key presses to the phone in its own time. A key can be held by several
 *  fingers. Presses shorter than the phone notices are stretched. */
final class Keys {
    static final long HOLD = 6240000, GAP = 3120000; // 60 and 30 ms of the 104 MHz board clock
    private static final class Event { final String key; final boolean down; Event(String k, boolean d) { key = k; down = d; } }
    private final Map<String, Integer> held = new HashMap<>();
    private final Map<String, Long> changed = new HashMap<>();
    private List<Event> events = new ArrayList<>();

    synchronized void press(String key) {
        int n = held.getOrDefault(key, 0);
        if (n == 0) events.add(new Event(key, true));
        held.put(key, n + 1);
    }
    synchronized void release(String key) {
        int n = held.getOrDefault(key, 0);
        if (n == 1) events.add(new Event(key, false));
        if (n > 0) held.put(key, n - 1);
    }
    synchronized void reset() { held.clear(); changed.clear(); events.clear(); }
    /** The commands due at guest time ticks, in order for each key. */
    synchronized List<String> due(long ticks) {
        List<String> out = new ArrayList<>();
        List<Event> later = new ArrayList<>();
        Set<String> wait = new HashSet<>();
        for (Event e : events) {
            long since = ticks - changed.getOrDefault(e.key, Long.MIN_VALUE / 2);
            if (wait.contains(e.key) || since < (e.down ? GAP : HOLD)) later.add(e);
            else { changed.put(e.key, ticks); out.add((e.down ? "hold " : "release ") + e.key); }
            wait.add(e.key);
        }
        events = later;
        return out;
    }
}
