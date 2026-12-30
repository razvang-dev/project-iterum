package org.iterum.ngage;

import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.concurrent.*;

/** JVM tests with synthetic MMC data only; the real picker requires Android. */
public final class CardExportTest {
    private static void check(boolean yes, String message) { if (!yes) throw new AssertionError(message); }
    private interface Attempt { void run() throws Exception; }
    private static void fails(Attempt attempt, String part) throws Exception {
        try { attempt.run(); throw new AssertionError("Expected failure: " + part); }
        catch (IOException e) { check(e.getMessage().contains(part), e.toString()); }
    }
    private static byte[] read(FileInputStream stream) throws IOException {
        try (FileInputStream in = stream; ByteArrayOutputStream out = new ByteArrayOutputStream()) {
            long count = CardExport.copy(in, out);
            check(count == out.size(), "size"); return out.toByteArray();
        }
    }
    public static void main(String[] args) throws Exception {
        Path dir = Files.createTempDirectory("iterum-card-export");
        ExecutorService executor = Executors.newSingleThreadExecutor();
        try {
            byte[] before = new byte[2 * 1024 * 1024 + 517], after = before.clone();
            new Random(46).nextBytes(before); new Random(4600).nextBytes(after);
            Path first = dir.resolve("Card.img"), other = dir.resolve("Other.img");
            Files.write(first, before); Files.write(other, new byte[] {1, 0, 3, 4});
            CardExport export = new CardExport(); File root = dir.toFile();
            check(Arrays.equals(before, read(export.open(root, "Card.img", 0))), "whole image");
            check(Arrays.equals(before, Files.readAllBytes(first)), "source unchanged");
            export.using("Card.img");
            check(Arrays.equals(new byte[] {1, 0, 3, 4}, read(export.open(root, "Other.img", 0))), "unrelated card never waits");
            fails(() -> { try (FileInputStream ignored = export.open(root, "Card.img", 5)) {} }, "still being saved");
            CountDownLatch requested = new CountDownLatch(1);
            Future<byte[]> waiting = executor.submit(() -> { requested.countDown(); return read(export.open(root, "Card.img", 5000)); });
            check(requested.await(1, TimeUnit.SECONDS), "worker started");
            try { waiting.get(100, TimeUnit.MILLISECONDS); throw new AssertionError("Read before close"); }
            catch (TimeoutException expected) { }
            Path replacement = dir.resolve("Card.img.tmp");
            Files.write(replacement, after);
            Files.move(replacement, first, StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING);
            export.released();
            check(Arrays.equals(after, waiting.get(2, TimeUnit.SECONDS)), "wait receives latest committed bytes");
            // Open descriptor remains the same committed image across a subsequent atomic replacement.
            try (FileInputStream old = export.open(root, "Card.img", 0)) {
                Files.write(replacement, before);
                Files.move(replacement, first, StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING);
                check(Arrays.equals(after, read(old)), "open descriptor stable");
            }
            fails(() -> { try (FileInputStream ignored = export.open(root, "../Card.img", 0)) {} }, "identified");
            fails(() -> { try (FileInputStream ignored = export.open(root, "Missing.img", 0)) {} }, "no longer");
            Path empty = dir.resolve("Empty.img"); Files.createFile(empty);
            fails(() -> read(export.open(root, "Empty.img", 0)), "empty");
            fails(() -> {
                try (FileInputStream in = export.open(root, "Card.img", 0)) {
                    CardExport.copy(in, new OutputStream() { @Override public void write(int ignored) throws IOException { throw new IOException("destination full"); } });
                }
            }, "destination full");
            check(Arrays.equals(before, Files.readAllBytes(first)), "failed export does not change source");
            System.out.println("CardExport JVM: complete bytes, no source mutation, unrelated card, close wait, timeout, snapshot stability, invalid/missing/empty source, destination failure PASS");
        } finally {
            executor.shutdownNow();
            try (java.util.stream.Stream<Path> paths = Files.walk(dir)) {
                for (Path path : (Iterable<Path>) paths.sorted(Comparator.reverseOrder())::iterator) Files.deleteIfExists(path);
            }
        }
    }
}
