package org.iterum.ngage;

import java.io.*;
import java.nio.*;
import java.nio.charset.StandardCharsets;
import java.util.*;
import java.util.regex.*;
import java.util.zip.*;

/** Memory card images: one from a zipped game, or a blank one. The same layout as
 *  tools/make_card.py: a partition table and one FAT16 volume. Every file is read
 *  back from the finished image and compared. */
final class CardBuilder {
    static final class Bad extends IOException { Bad(String s) { super(s); } }
    static final int[] SIZES = {8, 16, 32, 64, 128, 256, 512, 1024};
    private static final int S = 512, START = 32, ROOT = 512, DATE = (2004 - 1980) << 9 | 1 << 5 | 1;
    private static final Set<String> LITTER = new HashSet<>(Arrays.asList("__macosx", ".ds_store", "thumbs.db", "desktop.ini"));
    private static final Set<String> MARKERS = new HashSet<>(Arrays.asList("nc.dat", "cwivenc.dat", "cis.dat", "cwp.dat"));

    static final class Info { int mib, files; boolean ecp, nokia, made, unreadable, linux, linuxQd; // made: the nokia.dat is ours
        /** Every game: their cards were read-only from the factory. */
        boolean readOnly() { return ecp || nokia; } }

    static final String ABSENT = "ITERUM-NO-NOKIA-DAT!";
    private static final class Node {
        final String name; ZipEntry entry; final TreeMap<String, Node> children; int cluster; long size, crc; byte[] own;
        Node(String n, boolean folder) { name = n; children = folder ? new TreeMap<>() : null; }
    }

    /** A name for the card without any MMC-ID label: cards are identified by what is in them. */
    /** Names that lost their apostrophe on the way (Clancy_s) get it back. */
    static String apostrophe(String name) { return name.replaceAll("(?<=\\p{L})_s(?=[ .)-]|$)", "'s"); }

    static String cardName(String file) {
        String n = file.replaceFirst("(?i)\\.(zip|img|bin|mmc)$", "").replaceAll("(?i)[\\s_]*\\(?MMC-ID[ _][0-9a-f-]+\\)?", "");
        n = apostrophe(n.replaceAll("[/\\\\:*?\"<>|\\p{Cntrl}]", "_")).replaceAll("^[ _.]+|[ _.]+$", "");
        return (n.isEmpty() ? "game" : n) + ".img";
    }

    static Info fromZip(File zip, File out) throws IOException {
        try (ZipFile z = new ZipFile(zip)) {
            Map<List<String>, ZipEntry> files = new LinkedHashMap<>();
            Set<List<String>> folders = new LinkedHashSet<>();
            for (Enumeration<? extends ZipEntry> e = z.entries(); e.hasMoreElements(); ) {
                ZipEntry i = e.nextElement();
                String name = i.getName().replace('\\', '/');
                List<String> parts = new ArrayList<>();
                for (String p : name.split("/")) if (!p.isEmpty() && !p.equals(".")) parts.add(p);
                if (name.startsWith("/") || parts.isEmpty()) throw new Bad("Unsafe file name in the archive: " + name);
                boolean litter = false;
                for (String p : parts) {
                    if (p.equals("..") || Pattern.compile("[<>:\"|?*\\x00-\\x1f]").matcher(p).find() || p.endsWith(" ") || p.endsWith(".")) throw new Bad("Unusable file name in the archive: " + name);
                    litter |= LITTER.contains(p.toLowerCase(Locale.ROOT));
                }
                if (litter) continue;
                if (i.isDirectory()) folders.add(parts);
                else if (files.put(parts, i) != null) throw new Bad("Two files have the same name: " + name);
            }
            if (files.isEmpty()) throw new Bad("The archive has no files.");
            ZipEntry image = null; int images = 0; boolean system = false;
            for (Map.Entry<List<String>, ZipEntry> f : files.entrySet()) {
                List<String> p = f.getKey(); String leaf = p.get(p.size() - 1).toLowerCase(Locale.ROOT);
                if (leaf.matches(".*\\.(img|bin|mmc)") && mib(f.getValue().getSize()) > 0) { image = f.getValue(); images++; }
                for (String q : p.subList(0, p.size() - 1)) system |= q.equalsIgnoreCase("system");
            }
            if (images == 1 && !system) {
                try (InputStream in = z.getInputStream(image)) { copy(in, out); }
                if (crc(out, 0, out.length()) != image.getCrc()) throw new Bad("The card image in the archive is damaged.");
                return inspect(out);
            }
            List<String> root = root(files.keySet());
            Node top = new Node("", true);
            for (List<String> p : folders) if (p.size() > root.size() && p.subList(0, root.size()).equals(root)) put(top, p.subList(root.size(), p.size()), null);
            long total = 0; int count = 0; boolean music = false; Map<String, Set<String>> marks = new HashMap<>(); boolean nokia = false, game = false, made = false;
            for (Map.Entry<List<String>, ZipEntry> f : files.entrySet()) {
                List<String> p = f.getKey();
                if (p.size() <= root.size() || !p.subList(0, root.size()).equals(root)) continue;
                p = p.subList(root.size(), p.size());
                put(top, p, f.getValue()); total += f.getValue().getSize(); count++;
                String leaf = p.get(p.size() - 1).toLowerCase(Locale.ROOT);
                music |= leaf.endsWith(".mp3") || leaf.endsWith(".aac");
                game |= p.size() > 3 && p.get(0).equalsIgnoreCase("system") && p.get(1).equalsIgnoreCase("apps") && leaf.endsWith(".app");
                nokia |= p.size() == 1 && leaf.equals("nokia.dat");
                if (MARKERS.contains(leaf)) marks.computeIfAbsent(p.subList(0, p.size() - 1).toString().toLowerCase(Locale.ROOT), k -> new HashSet<>()).add(leaf);
            }
            // The phone refuses a game whose card has no nokia.dat. The core replaces this
            // with one that belongs to the card's synthetic ID.
            if (!nokia && game) {
                Node n = new Node("nokia.dat", false); n.own = ABSENT.getBytes(StandardCharsets.US_ASCII); n.size = n.own.length;
                CRC32 c = new CRC32(); c.update(n.own); n.crc = c.getValue(); top.children.put("nokia.dat", n); total += n.size; count++; nokia = made = true;
            }
            for (int mib : SIZES) {
                if (total + (1 << 20) > (long) mib << 20 || music && mib < 16) continue;
                if (!write(z, top, out, mib, 1 << 20)) continue;
                Info i = new Info(); i.mib = mib; i.files = count; i.nokia = nokia; i.made = made;
                for (Set<String> m : marks.values()) i.ecp |= m.equals(MARKERS);
                return i;
            }
            throw new Bad("The files do not fit on a 1024 MB card.");
        }
    }
    static Info blank(File out, int mib) throws IOException {
        write(null, new Node("", true), out, mib, 0);
        Info i = new Info(); i.mib = mib; return i;
    }
    static int mib(long bytes) { for (int m : SIZES) if (bytes == (long) m << 20) return m; return 0; }

    /** The folder that is the card's top level: the one holding System. */
    private static List<String> root(Set<List<String>> files) throws Bad {
        Set<List<String>> roots = new HashSet<>(); int depth = Integer.MAX_VALUE;
        for (List<String> p : files) for (int i = 0; i + 1 < p.size(); i++)
            if (p.get(i).equalsIgnoreCase("system")) { roots.add(new ArrayList<>(p.subList(0, i))); depth = Math.min(depth, i); }
        if (!roots.isEmpty()) {
            List<List<String>> best = new ArrayList<>();
            for (List<String> r : roots) if (r.size() == depth) best.add(r);
            if (best.size() > 1) throw new Bad("The archive has more than one game.");
            return best.get(0);
        }
        List<String> root = new ArrayList<>();
        while (true) { // no System folder: leave out folders that only wrap the rest
            Set<String> first = new HashSet<>(); boolean leaf = false;
            for (List<String> p : files) { first.add(p.get(root.size())); leaf |= p.size() == root.size() + 1; }
            if (first.size() != 1 || leaf) return root;
            root.add(first.iterator().next());
        }
    }
    private static void put(Node at, List<String> path, ZipEntry file) throws Bad {
        for (int i = 0; i < path.size(); i++) {
            String key = path.get(i).toLowerCase(Locale.ROOT); boolean last = i == path.size() - 1;
            Node next = at.children.get(key);
            if (next == null) at.children.put(key, next = new Node(path.get(i), !(last && file != null)));
            else if (last && file != null || next.children == null) throw new Bad("Two files have the same name on a memory card: " + String.join("/", path));
            if (last && file != null) { next.entry = file; next.size = file.getSize(); next.crc = file.getCrc(); }
            at = next;
        }
    }

    // --- the volume
    private static final class Volume {
        RandomAccessFile f; int spc, fatsz, clusters, data0, csize; char[] fat; int used = 2;
        long at(int cluster) { return (data0 + (long) (cluster - 2) * spc) * S; }
        int take(long bytes) {
            int n = (int) Math.max(1, (bytes + csize - 1) / csize), first = used;
            if (first + n > clusters + 2) return 0;
            for (int i = 0; i < n; i++) fat[first + i] = (char) (i == n - 1 ? 0xffff : first + i + 1);
            used += n; return first;
        }
    }
    /** False if the files do not fit with room to spare. */
    private static boolean write(ZipFile z, Node top, File out, int mib, int spare) throws IOException {
        long total = mib * 2048L, vol = total - START;
        Volume v = new Volume(); v.spc = mib > 16 ? mib / 32 : 1;
        while (vol / v.spc > 65000) v.spc *= 2;
        for (v.fatsz = 1; ; ) {
            v.clusters = (int) ((vol - 1 - 2L * v.fatsz - ROOT * 32 / S) / v.spc);
            int need = ((v.clusters + 2) * 2 + S - 1) / S;
            if (need <= v.fatsz) break;
            v.fatsz = need;
        }
        v.fat = new char[v.clusters + 2]; v.fat[0] = 0xfff8; v.fat[1] = 0xffff;
        v.data0 = START + 1 + 2 * v.fatsz + ROOT * 32 / S; v.csize = v.spc * S;
        if (out.exists() && !out.delete()) throw new IOException("cannot replace " + out.getName());
        try (RandomAccessFile f = new RandomAccessFile(out, "rw")) {
            f.setLength(total * S); v.f = f;
            if (!folder(v, z, top, null)) return false;
            if ((long) (v.clusters + 2 - v.used) * v.csize < spare) return false;
            byte[] label = "ITERUM     ".getBytes(StandardCharsets.US_ASCII);
            ByteBuffer b = ByteBuffer.allocate(S).order(ByteOrder.LITTLE_ENDIAN);
            b.put(new byte[]{(byte) 0xeb, 0x3c, (byte) 0x90}).put("ITERUM  ".getBytes(StandardCharsets.US_ASCII)).putShort((short) S).put((byte) v.spc).putShort((short) 1).put((byte) 2)
                .putShort((short) ROOT).putShort((short) (vol < 65536 ? vol : 0)).put((byte) 0xf8).putShort((short) v.fatsz).putShort((short) 32).putShort((short) 16).putInt(START)
                .putInt((int) (vol < 65536 ? 0 : vol)).put((byte) 0x80).put((byte) 0).put((byte) 0x29).putInt(1).put(label).put("FAT16   ".getBytes(StandardCharsets.US_ASCII));
            b.put(510, (byte) 0x55).put(511, (byte) 0xaa);
            f.seek((long) START * S); f.write(b.array());
            ByteBuffer t = ByteBuffer.allocate(v.fatsz * S).order(ByteOrder.LITTLE_ENDIAN);
            for (int i = 0; i < v.used; i++) t.putShort((short) v.fat[i]);
            for (int k = 0; k < 2; k++) { f.seek((START + 1 + (long) k * v.fatsz) * S); f.write(t.array()); }
            ByteBuffer m = ByteBuffer.allocate(S).order(ByteOrder.LITTLE_ENDIAN); m.position(446);
            m.put((byte) 0x80).put(new byte[]{1, 1, 0}).put((byte) (vol < 65536 ? 4 : 6)).put(new byte[]{(byte) 0xfe, (byte) 0xff, (byte) 0xff}).putInt(START).putInt((int) vol);
            m.put(510, (byte) 0x55).put(511, (byte) 0xaa);
            f.seek(0); f.write(m.array());
        }
        verify(v, top, out);
        return true;
    }
    private static boolean folder(Volume v, ZipFile z, Node dir, Node parent) throws IOException {
        int count = parent == null ? 1 : 2;
        for (Node n : dir.children.values()) count += 1 + (n.name.length() + 12) / 13;
        if (parent == null) { if (count > ROOT) throw new Bad("Too many files in the card's top folder."); }
        else if ((dir.cluster = v.take(count * 32L)) == 0) return false;
        ByteArrayOutputStream body = new ByteArrayOutputStream(); Set<String> used = new HashSet<>();
        if (parent == null) entry(body, "ITERUM     ", 8, 0, 0);
        else { entry(body, ".          ", 16, dir.cluster, 0); entry(body, "..         ", 16, parent.cluster, 0); }
        byte[] buffer = new byte[1 << 16];
        for (Node n : dir.children.values()) {
            if (n.children != null) { if (!folder(v, z, n, dir)) return false; }
            else if (n.size > 0) {
                if ((n.cluster = v.take(n.size)) == 0) return false;
                v.f.seek(v.at(n.cluster)); long left = n.size;
                try (InputStream in = n.own != null ? new ByteArrayInputStream(n.own) : z.getInputStream(n.entry)) {
                    for (int k; (k = in.read(buffer)) > 0; left -= k) { if (k > left) throw new Bad("The archive is damaged: " + n.name); v.f.write(buffer, 0, k); }
                } catch (ZipException e) { throw new Bad("The archive is damaged: " + n.name); }
                if (left != 0) throw new Bad("The archive is damaged: " + n.name);
            }
            names(body, n.name, used, n.children != null ? 16 : 32, n.cluster, n.children != null ? 0 : n.size);
        }
        v.f.seek(parent == null ? (START + 1 + 2L * v.fatsz) * S : v.at(dir.cluster)); v.f.write(body.toByteArray());
        return true;
    }
    private static void verify(Volume v, Node dir, File out) throws IOException {
        for (Node n : dir.children.values()) {
            if (n.children != null) verify(v, n, out);
            else if (n.size > 0 && crc(out, v.at(n.cluster), n.size) != n.crc) throw new Bad("The archive is damaged: " + n.name);
        }
    }
    private static String clean(String s) {
        StringBuilder o = new StringBuilder();
        for (char c : s.toUpperCase(Locale.ROOT).toCharArray()) if (c < 128 && (Character.isLetterOrDigit(c) || "_-~!#$%&'()@^`{}".indexOf(c) >= 0)) o.append(c);
        return o.toString();
    }
    private static String pad(String s, int n) { StringBuilder o = new StringBuilder(s); while (o.length() < n) o.append(' '); return o.substring(0, n); }
    private static void names(ByteArrayOutputStream out, String name, Set<String> used, int attr, int cluster, long size) throws IOException {
        int dot = name.lastIndexOf('.'); String base = dot > 0 ? name.substring(0, dot) : name, ext = dot > 0 ? name.substring(dot + 1) : "";
        String b = clean(base), e = clean(ext); if (e.length() > 3) e = e.substring(0, 3);
        String plain = pad(b, 8) + pad(e, 3);
        boolean exact = name.equals(name.toUpperCase(Locale.ROOT)) && b.length() <= 8 && ext.length() <= 3 && b.equals(base) && e.equals(ext);
        if (!exact || used.contains(plain)) for (int i = 1; ; i++) {
            String t = "~" + i; plain = pad(b.substring(0, Math.min(b.length(), 8 - t.length())) + t, 8) + pad(e, 3);
            if (!used.contains(plain)) break;
        }
        used.add(plain);
        if (!exact) {
            int c = 0; for (byte x : plain.getBytes(StandardCharsets.US_ASCII)) c = ((c >> 1 | (c & 1) << 7) + (x & 255)) & 255;
            if (name.length() > 255) throw new Bad("File name too long: " + name);
            int parts = (name.length() + 12) / 13;
            for (int i = parts; i > 0; i--) {
                byte[] u = new byte[26];
                for (int k = 0; k < 13; k++) { int at = (i - 1) * 13 + k; int ch = at < name.length() ? name.charAt(at) : at == name.length() ? 0 : 0xffff; u[2 * k] = (byte) ch; u[2 * k + 1] = (byte) (ch >> 8); }
                out.write(i | (i == parts ? 64 : 0)); out.write(u, 0, 10); out.write(15); out.write(0); out.write(c); out.write(u, 10, 12); out.write(0); out.write(0); out.write(u, 22, 4);
            }
        }
        entry(out, plain, attr, cluster, size);
    }
    private static void entry(ByteArrayOutputStream out, String name, int attr, int cluster, long size) throws IOException {
        out.write(ByteBuffer.allocate(32).order(ByteOrder.LITTLE_ENDIAN).put(name.getBytes(StandardCharsets.US_ASCII)).put((byte) attr).put((byte) 0).put((byte) 0).putShort((short) 0)
            .putShort((short) DATE).putShort((short) DATE).putShort((short) 0).putShort((short) 0).putShort((short) DATE).putShort((short) cluster).putInt((int) size).array());
    }

    // --- reading
    static void copy(InputStream in, OutputStream out) throws IOException { byte[] b = new byte[1 << 16]; for (int n; (n = in.read(b)) > 0; ) out.write(b, 0, n); }
    static void copy(InputStream in, File out) throws IOException {
        try (OutputStream o = new FileOutputStream(out)) { byte[] b = new byte[1 << 16]; for (int n; (n = in.read(b)) > 0; ) o.write(b, 0, n); }
    }
    static long crc(File f, long at, long n) throws IOException {
        CRC32 c = new CRC32(); byte[] b = new byte[1 << 16];
        try (RandomAccessFile r = new RandomAccessFile(f, "r")) { r.seek(at); while (n > 0) { int k = r.read(b, 0, (int) Math.min(n, b.length)); if (k < 0) break; c.update(b, 0, k); n -= k; } }
        return c.getValue();
    }
    /** What is on a card image, FAT12 or FAT16, with or without a partition table. */
    static Info inspect(File f) throws IOException {
        Info i = new Info(); i.mib = mib(f.length());
        if (i.mib == 0) throw new Bad("A card image must be 8, 16, 32, 64, 128, 256, 512 or 1024 MB.");
        try (RandomAccessFile r = new RandomAccessFile(f, "r")) {
            byte[] s = new byte[S]; r.readFully(s); long start = 0; ByteBuffer b = ByteBuffer.wrap(s).order(ByteOrder.LITTLE_ENDIAN);
            if (b.getShort(11) != S && b.getShort(510) == (short) 0xaa55) { start = b.getInt(454) & 0xffffffffL; if (start * S >= f.length()) return i; r.seek(start * S); r.readFully(s); }
            if (b.getShort(11) != S || s[13] == 0) return i; // raw or unknown: the phone will tell
            int spc = s[13] & 255, res = b.getShort(14) & 0xffff, fats = s[16], roots = b.getShort(17) & 0xffff, fs = b.getShort(22) & 0xffff; long tot = b.getShort(19) & 0xffff; if (tot == 0) tot = b.getInt(32) & 0xffffffffL;
            long rootAt = start + res + (long) fats * fs, data = rootAt + roots * 32 / S; boolean wide = (tot - (data - start)) / spc >= 4085;
            byte[] fat = new byte[fs * S]; r.seek((start + res) * S); r.readFully(fat);
            byte[] dir = new byte[roots * 32]; r.seek(rootAt * S); r.readFully(dir);
            Map<String, Set<String>> marks = new HashMap<>(); scan(r, dir, "", 0, i, marks, fat, wide, data, spc);
            for (Set<String> m : marks.values()) i.ecp |= m.equals(MARKERS);
        } catch (EOFException | RuntimeException ignored) { }
        return i;
    }
    private static void scan(RandomAccessFile r, byte[] dir, String path, int depth, Info i, Map<String, Set<String>> marks, byte[] fat, boolean wide, long data, int spc) throws IOException {
        StringBuilder full = new StringBuilder();
        for (int e = 0; e + 32 <= dir.length && dir[e] != 0; e += 32) {
            int attr = dir[e + 11] & 255;
            if (dir[e] == (byte) 0xe5) { full.setLength(0); continue; }
            if (attr == 15) {
                if ((dir[e] & 64) != 0) full.setLength(0);
                StringBuilder part = new StringBuilder();
                for (int at : new int[]{1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30}) { char ch = (char) (dir[e + at] & 255 | (dir[e + at + 1] & 255) << 8); if (ch == 0) break; part.append(ch); }
                full.insert(0, part); continue;
            }
            String longName = full.toString(); full.setLength(0);
            if ((attr & 8) != 0 || dir[e] == '.') continue;
            String n = new String(dir, e, 8, StandardCharsets.ISO_8859_1).trim(), x = new String(dir, e + 8, 3, StandardCharsets.ISO_8859_1).trim(); if (!x.isEmpty()) n += "." + x; n = (longName.isEmpty() ? n : longName).toLowerCase(Locale.ROOT);
            if ((attr & 16) == 0) { i.files++; if (path.isEmpty() && n.equals("nokia.dat")) i.nokia = true; if (path.equals("/ngboot") && n.equals("image.bin")) i.linux = true; if (path.equals("/ngboot") && n.equals("qd.bin")) i.linuxQd = true; if (MARKERS.contains(n)) marks.computeIfAbsent(path, k -> new HashSet<>()).add(n); continue; }
            if (depth > 12) continue;
            ByteArrayOutputStream sub = new ByteArrayOutputStream(); int c = dir[e + 26] & 255 | (dir[e + 27] & 255) << 8;
            for (int guard = 0; c >= 2 && c < (wide ? 0xfff0 : 0xff0) && guard < 4096; guard++) {
                byte[] b = new byte[spc * S]; r.seek((data + (long) (c - 2) * spc) * S); r.readFully(b); sub.write(b);
                int at = wide ? c * 2 : c * 3 / 2, w = fat[at] & 255 | (fat[at + 1] & 255) << 8; c = wide ? w : (c & 1) == 0 ? w & 0xfff : w >> 4;
            }
            scan(r, sub.toByteArray(), path + "/" + n, depth + 1, i, marks, fat, wide, data, spc);
        }
    }
}
