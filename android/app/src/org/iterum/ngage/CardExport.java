package org.iterum.ngage;

import java.io.*;
import java.util.concurrent.TimeUnit;

/** An export reads the saved MMC, never the guest's mutable memory.
 *  Only the card currently being prepared/played/closed needs to wait.
 *  Native card saves replace the whole image atomically. An open input
 *  descriptor continues to refer to that committed image. */
final class CardExport {
    private String inUse;
    synchronized void using(String name) { inUse = name; }
    synchronized void released() { inUse = null; notifyAll(); }

    synchronized FileInputStream open(File directory, String name, long timeoutMillis) throws IOException {
        if (name == null || !name.endsWith(".img") || !new File(name).getName().equals(name))
            throw new IOException("The card to export could not be identified.");
        long deadline = System.nanoTime() + TimeUnit.MILLISECONDS.toNanos(timeoutMillis);
        while (name.equals(inUse)) {
            long left = deadline - System.nanoTime();
            if (left <= 0) throw new IOException("The card is still being saved. Try exporting again in a moment.");
            try { TimeUnit.NANOSECONDS.timedWait(this, left); }
            catch (InterruptedException e) { Thread.currentThread().interrupt(); throw new IOException("Card export interrupted.", e); }
        }
        File file = new File(directory, name);
        if (!file.isFile()) throw new IOException("The card is no longer in the game list.");
        return new FileInputStream(file);
    }

    /** Stream the entire image, including empty sectors, without allocating its full size. */
    static long copy(FileInputStream in, OutputStream out) throws IOException {
        long expected = in.getChannel().size(), total = 0;
        if (expected <= 0) throw new IOException("The card image is empty.");
        byte[] buffer = new byte[64 * 1024];
        for (int n; (n = in.read(buffer)) != -1;) {
            out.write(buffer, 0, n); total += n;
        }
        if (total != expected) throw new IOException("The card image changed during export.");
        out.flush();
        return total;
    }
}
