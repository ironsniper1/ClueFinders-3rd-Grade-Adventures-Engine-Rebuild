// Converts ClueFinders ASEQ animations (from grp-extract.ps1 output) to PNG frames.
//
// ASEQ layout (little-endian):
//   u16 version(1) | u16 frameCount | u16 fps | u16 ? | u16 ?
//   u32 frameOffset[frameCount]   (relative to the start of the frame data)
//   u32 checksum | u16 stepCount
//   step[stepCount], 8 bytes each: i16 dx | i16 dy | i16 frame (or code: -4 start, -2 loop, -1 end) | u16 extra
//   frame data: per frame  u16 type(4) | u16 width | u16 height | rows
//   row: commands until width pixels are filled:
//     00 n        skip n pixels (transparent)
//     FF c n      n pixels of colour c
//     n (1..FE)   n literal colour bytes follow
// RRGB palette: 256 entries of u16 R, G, B (big-endian, Mac style); the high byte is used.
//
// Palette choice for an ASEQ at <dir>\ASEQ\<id>.aseq: <dir>\RRGB\<id>.rrgb, else the lowest-id
// RRGB in <dir>\RRGB, else the same search in each parent folder, else the default palette
// (arg 3, a .rrgb file).
//
// usage: java AseqConvert.java <extracted dir> <output dir> <default .rrgb>
// Output: <output>\<same relative path without .aseq>\frame_NN.png and sequence.txt; report.csv
import java.awt.image.BufferedImage;
import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.stream.*;
import javax.imageio.ImageIO;

public class AseqConvert {
    static int u16(byte[] b, int o) { return (b[o] & 0xff) | (b[o + 1] & 0xff) << 8; }
    static int s16(byte[] b, int o) { return (short) u16(b, o); }
    static long u32(byte[] b, int o) { return (u16(b, o) | (long) u16(b, o + 2) << 16) & 0xffffffffL; }

    static Map<Path, int[]> palCache = new HashMap<>();
    static int[] loadPal(Path p) throws IOException {
        int[] c = palCache.get(p);
        if (c != null) return c;
        byte[] b = Files.readAllBytes(p);
        c = new int[256];
        for (int i = 0; i < 256 && i * 6 + 5 < b.length; i++)
            c[i] = 0xff000000 | (b[i * 6] & 0xff) << 16 | (b[i * 6 + 2] & 0xff) << 8 | (b[i * 6 + 4] & 0xff);
        palCache.put(p, c);
        return c;
    }

    static Path findPal(Path aseq, Path root, Path def) throws IOException {
        String id = aseq.getFileName().toString().replace(".aseq", "").replaceAll("-\\d+$", "");
        for (Path dir = aseq.getParent().getParent(); dir != null && dir.startsWith(root); dir = dir.getParent()) {
            Path rr = dir.resolve("RRGB");
            if (Files.isDirectory(rr)) {
                Path same = rr.resolve(id + ".rrgb");
                if (Files.exists(same)) return same;
                try (Stream<Path> s = Files.list(rr)) {
                    Optional<Path> low = s.filter(p -> p.toString().endsWith(".rrgb"))
                            .min(Comparator.comparingLong(p -> Long.parseLong(p.getFileName().toString().replaceAll("\\D.*", ""))));
                    if (low.isPresent()) return low.get();
                }
            }
            // the scene palette often sits in a nested group next to the background: <dir>\RGrp\<n>\RRGB
            Path groups = dir.resolve("RGrp");
            if (Files.isDirectory(groups)) {
                try (Stream<Path> s = Files.walk(groups, 3)) {
                    Optional<Path> low = s.filter(p -> p.toString().endsWith(".rrgb"))
                            .min(Comparator.comparingLong(p -> Long.parseLong(p.getFileName().toString().replaceAll("\\D.*", ""))));
                    if (low.isPresent()) return low.get();
                }
            }
            if (dir.equals(root)) break;
        }
        // groups without a palette pair with a palette group: WS107a -> WS107aP, KY1 -> KY1P, MMA1 -> MMA1-1P
        String top = root.relativize(aseq).getName(0).toString();
        for (String cand : new String[] { top + "P", top + "-1P" }) {
            try (Stream<Path> s = Files.list(root)) {
                Optional<Path> pd = s.filter(p -> p.getFileName().toString().equalsIgnoreCase(cand)).findFirst();
                if (pd.isPresent()) {
                    try (Stream<Path> w = Files.walk(pd.get())) {
                        Optional<Path> low = w.filter(p -> p.toString().endsWith(".rrgb"))
                                .min(Comparator.comparingLong(p -> Long.parseLong(p.getFileName().toString().replaceAll("\\D.*", ""))));
                        if (low.isPresent()) return low.get();
                    }
                }
            }
        }
        return def;
    }

    public static void main(String[] a) throws Exception {
        Path root = Paths.get(a[0]), out = Paths.get(a[1]), def = Paths.get(a[2]);
        List<Path> files;
        try (Stream<Path> s = Files.walk(root)) { files = s.filter(p -> p.toString().endsWith(".aseq")).sorted().collect(Collectors.toList()); }
        int ok = 0, bad = 0, frames = 0;
        try (PrintWriter rep = new PrintWriter(Files.newBufferedWriter(out.resolve("report.csv")))) {
            rep.println("aseq,frames,fps,steps,palette,status");
            for (Path f : files) {
                String rel = root.relativize(f).toString().replace(".aseq", "");
                Path pal = findPal(f, root, def);
                String status;
                try {
                    int n = convert(Files.readAllBytes(f), out.resolve(rel), loadPal(pal), rep, rel, root.relativize(pal).toString());
                    frames += n; ok++; continue;
                } catch (Exception e) {
                    status = "ERROR " + e.getMessage();
                    bad++;
                }
                rep.printf("%s,,,,%s,%s%n", rel, root.relativize(pal), status.replace(',', ';'));
            }
        }
        System.out.printf("ASEQ converted=%d failed=%d frames=%d%n", ok, bad, frames);
    }

    static int convert(byte[] b, Path dir, int[] pal, PrintWriter rep, String rel, String palName) throws Exception {
        if (u16(b, 0) != 1) throw new Exception("version " + u16(b, 0));
        int n = u16(b, 2), fps = u16(b, 4);
        long[] off = new long[n];
        for (int i = 0; i < n; i++) off[i] = u32(b, 10 + 4 * i);
        int p = 10 + 4 * n + 4;
        int steps = u16(b, p); p += 2;
        int[][] st = new int[steps][];
        for (int i = 0; i < steps; i++, p += 8) st[i] = new int[] { s16(b, p), s16(b, p + 2), s16(b, p + 4), u16(b, p + 6) };
        int base = p;
        Files.createDirectories(dir);
        for (int i = 0; i < n; i++) {
            int q = (int) (base + off[i]);
            int end = i + 1 < n ? (int) (base + off[i + 1]) : b.length;
            int type = u16(b, q), w = u16(b, q + 2), h = u16(b, q + 4);
            if (type != 4) throw new Exception("frame " + i + " type " + type);
            q += 6;
            BufferedImage img = new BufferedImage(Math.max(w, 1), Math.max(h, 1), BufferedImage.TYPE_INT_ARGB);
            for (int y = 0; y < h; y++) {
                int x = 0;
                while (x < w) {
                    int c = b[q++] & 0xff;
                    if (c == 0) { x += b[q++] & 0xff; }
                    else if (c == 0xff) { int col = b[q++] & 0xff, k = b[q++] & 0xff; for (int j = 0; j < k; j++) img.setRGB(x++, y, pal[col]); }
                    else { for (int j = 0; j < c; j++) img.setRGB(x++, y, pal[b[q++] & 0xff]); }
                }
                if (x != w) throw new Exception("frame " + i + " row " + y + " overruns width (" + x + "/" + w + ")");
            }
            if (q != end && !(i == n - 1 && end - q <= 1)) throw new Exception("frame " + i + " ends at " + q + " not " + end);
            ImageIO.write(img, "png", dir.resolve(String.format("frame_%02d.png", i)).toFile());
        }
        try (PrintWriter s = new PrintWriter(Files.newBufferedWriter(dir.resolve("sequence.txt")))) {
            s.printf("frames %d, fps %d, palette %s%n", n, fps, palName);
            s.println("step  dx  dy  frame (-4 start, -2 loop, -1 end)  extra");
            for (int i = 0; i < steps; i++) s.printf("%4d %4d %4d %6d %8d%n", i, st[i][0], st[i][1], st[i][2], st[i][3]);
        }
        rep.printf("%s,%d,%d,%d,%s,ok%n", rel, n, fps, steps, palName);
        return n;
    }
}
