// ClueFinders 3rd Grade: ASEQ -> PNG cels + index.js for the animation viewer.
// Same engine ("trinkets") and ASEQ format as 4th Grade (see cf4\decomp\notes\ASEQ_FORMAT.md):
//   i16 nSeqs | i16 nCels | u8 fps | u8 swap(1 = big-endian) | i16 ? | i16 ?
//   i32 celOffset[nCels] (relative to CEL BASE)
//   nSeqs x 4 bytes registration point: x = b0 | (b2&0x0F)<<8, y = b1 | (b2&0xF0)<<4, >0x800 negative; b3 flags
//   nSeqs x { i16 nSteps ; nSteps x { i16 x, i16 y, i16 cel, i16 extra } }
//   CEL BASE: per cel  u16 type (not swapped) | i16 w | i16 h | RLE (FF c n run, 00 n skip, k literals)
//   step cel: >=0 show cel; -1 end; -2 loop; -4 pause/settle; -101 sound (extra = WAVE id); <=-500 script event
//
// Input: grp-extract.ps1 output (<grp>\[RGrp\<n>\...]<TYPE>\<id>.<ext>)
// Output: <out>\<arc>\<id>\celNNN.png + sequence.txt, <out>\index.js, <out>\report.csv
//   arc = top grp name, plus ".<n>" for each nested group (e.g. WS513.14550)
// Palette: same id in the same group, else lowest-id RRGB in the group or its nested groups,
//   else in each parent, else the paired palette group (WS107a -> WS107aP, KY1 -> KY1P,
//   MMA1 -> MMA1-1P), else the default (arg 3).
// usage: java AseqExport.java <extracted dir> <out dir> <default .rrgb> <path prefix of extracted dir in index.js>
import java.awt.image.BufferedImage;
import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.stream.*;
import javax.imageio.ImageIO;

public class AseqExport {
    static boolean be;
    static int u8(byte[] b, int o) { return b[o] & 0xff; }
    static int s16(byte[] b, int o) { return (short) (be ? (u8(b, o) << 8 | u8(b, o + 1)) : (u8(b, o) | u8(b, o + 1) << 8)); }
    static long s32(byte[] b, int o) { return be ? ((long) u8(b, o) << 24 | u8(b, o + 1) << 16 | u8(b, o + 2) << 8 | u8(b, o + 3))
                                                 : (u8(b, o) | u8(b, o + 1) << 8 | u8(b, o + 2) << 16 | (long) u8(b, o + 3) << 24); }

    static long idOf(Path p) { return Long.parseLong(p.getFileName().toString().replaceAll("\\D.*", "")); }
    static Optional<Path> lowest(Path dir, int depth) throws IOException {
        if (!Files.isDirectory(dir)) return Optional.empty();
        try (Stream<Path> s = Files.walk(dir, depth)) { return s.filter(p -> p.toString().endsWith(".rrgb")).min(Comparator.comparingLong(AseqExport::idOf)); }
    }

    static Path findPal(Path aseq, Path root, Path def) throws IOException {
        String id = aseq.getFileName().toString().replaceAll("\\..*$", "").replaceAll("-\\d+$", "");
        for (Path dir = aseq.getParent().getParent(); dir != null && dir.startsWith(root) && !dir.equals(root); dir = dir.getParent()) {
            Path same = dir.resolve("RRGB").resolve(id + ".rrgb");
            if (Files.exists(same)) return same;
            Optional<Path> p = lowest(dir.resolve("RRGB"), 1);
            if (p.isPresent()) return p.get();
            p = lowest(dir.resolve("RGrp"), 3);
            if (p.isPresent()) return p.get();
        }
        String top = root.relativize(aseq).getName(0).toString();
        for (String cand : new String[] { top + "P", top + "-1P" }) {
            try (Stream<Path> s = Files.list(root)) {
                Optional<Path> pd = s.filter(p -> p.getFileName().toString().equalsIgnoreCase(cand)).findFirst();
                if (pd.isPresent()) { Optional<Path> p = lowest(pd.get(), 8); if (p.isPresent()) return p.get(); }
            }
        }
        return def;
    }

    static Map<Path, int[]> pals = new HashMap<>();
    static int[] pal(Path p) throws IOException {
        if (pals.containsKey(p)) return pals.get(p);
        byte[] b = Files.readAllBytes(p); int[] c = new int[256];
        for (int i = 0; i < 256 && i * 6 + 5 < b.length; i++) c[i] = 0xff000000 | u8(b, i * 6) << 16 | u8(b, i * 6 + 2) << 8 | u8(b, i * 6 + 4);
        pals.put(p, c); return c;
    }

    /** "WS513\RGrp\14550\ASEQ\14550.aseq" -> "WS513.14550" */
    static String arcOf(Path rel) {
        StringBuilder a = new StringBuilder(rel.getName(0).toString());
        for (int i = 1; i + 1 < rel.getNameCount(); i++)
            if (rel.getName(i).toString().equals("RGrp")) a.append('.').append(rel.getName(i + 1));
        return a.toString();
    }

    static String js(String s) { return "\"" + s.replace("\\", "/").replace("\"", "\\\"") + "\""; }

    public static void main(String[] a) throws Exception {
        Path root = Paths.get(a[0]), out = Paths.get(a[1]), def = Paths.get(a[2]);
        String prefix = a[3];
        List<Path> files;
        try (Stream<Path> s = Files.walk(root)) { files = s.filter(p -> p.toString().endsWith(".aseq")).collect(Collectors.toList()); }
        // wav lookup: arc|id -> path, and id -> first path
        Map<String, String> wavArc = new HashMap<>(); Map<Integer, String> wavAny = new HashMap<>();
        try (Stream<Path> s = Files.walk(root)) {
            for (Path w : (Iterable<Path>) s.filter(p -> p.toString().endsWith(".wav"))::iterator) {
                Path rel = root.relativize(w);
                int id; try { id = (int) idOf(w); } catch (Exception e) { continue; }
                String path = prefix + rel.toString().replace('\\', '/');
                wavArc.putIfAbsent(arcOf(rel) + "|" + id, path);
                wavAny.putIfAbsent(id, path);
            }
        }
        TreeMap<String, TreeMap<Long, String>> arcs = new TreeMap<>(String.CASE_INSENSITIVE_ORDER);
        Map<String, String> snd = new LinkedHashMap<>();
        int ok = 0, bad = 0, cels = 0, sndCues = 0, sndFound = 0;
        Files.createDirectories(out);
        try (PrintWriter rep = new PrintWriter(Files.newBufferedWriter(out.resolve("report.csv")))) {
            rep.println("arc,id,seqs,cels,fps,palette,status");
            for (Path f : files) {
                Path rel = root.relativize(f);
                String arc = arcOf(rel);
                String fname = f.getFileName().toString().replace(".aseq", "");
                long id = Long.parseLong(fname.replaceAll("-.*", ""));
                if (fname.contains("-")) arc = arc + "~dup" + fname.replaceAll(".*-", "");
                Path palP = findPal(f, root, def);
                String palName = root.relativize(palP).toString().replace('\\', '/');
                try {
                    byte[] b = Files.readAllBytes(f);
                    be = u8(b, 5) == 1;
                    int nSeq = s16(b, 0), nCel = s16(b, 2), fps = u8(b, 4);
                    if (nSeq < 0 || nSeq > 64 || nCel < 0 || nCel > 4096) throw new Exception("bad header");
                    int p = 10;
                    long[] off = new long[nCel];
                    for (int i = 0; i < nCel; i++, p += 4) off[i] = s32(b, p);
                    int[][] reg = new int[nSeq][];
                    for (int i = 0; i < nSeq; i++, p += 4) {
                        int x = u8(b, p) | (u8(b, p + 2) & 0x0f) << 8, y = u8(b, p + 1) | (u8(b, p + 2) & 0xf0) << 4;
                        if (x > 0x800) x = 0x800 - x; if (y > 0x800) y = 0x800 - y;
                        reg[i] = new int[] { x, y, u8(b, p + 3) };
                    }
                    List<int[][]> seqs = new ArrayList<>();
                    for (int i = 0; i < nSeq; i++) {
                        int n = s16(b, p); p += 2;
                        int[][] st = new int[n][];
                        for (int k = 0; k < n; k++, p += 8) st[k] = new int[] { s16(b, p), s16(b, p + 2), s16(b, p + 4), s16(b, p + 6) & 0xffff };
                        seqs.add(st);
                    }
                    int base = p;
                    Path dir = out.resolve(arc).resolve(Long.toString(id));
                    Files.createDirectories(dir);
                    int[] cp = pal(palP);
                    int[][] sizes = new int[nCel][];
                    for (int i = 0; i < nCel; i++) {
                        int q = (int) (base + off[i]);
                        int end = i + 1 < nCel ? (int) (base + off[i + 1]) : b.length;
                        int w = s16(b, q + 2), h = s16(b, q + 4);
                        q += 6;
                        sizes[i] = new int[] { w, h };
                        BufferedImage img = new BufferedImage(Math.max(w, 1), Math.max(h, 1), BufferedImage.TYPE_INT_ARGB);
                        for (int y = 0; y < h; y++) {
                            int x = 0;
                            while (x < w) {
                                int c = u8(b, q++);
                                if (c == 0) x += u8(b, q++);
                                else if (c == 0xff) { int col = u8(b, q++), k = u8(b, q++); for (int j = 0; j < k; j++) img.setRGB(x++, y, cp[col]); }
                                else for (int j = 0; j < c; j++) img.setRGB(x++, y, cp[u8(b, q++)]);
                            }
                            if (x != w) throw new Exception("cel " + i + " row " + y + " overruns width");
                        }
                        if (q > end || (q != end && i + 1 < nCel)) throw new Exception("cel " + i + " ends at " + q + " not " + end);
                        ImageIO.write(img, "png", dir.resolve(String.format("cel%03d.png", i)).toFile());
                        cels++;
                    }
                    StringBuilder e = new StringBuilder();
                    e.append("{id:").append(id).append(",pal:").append(js(palName)).append(",fps:").append(fps).append(",c:[");
                    for (int i = 0; i < nCel; i++) e.append(i > 0 ? "," : "").append('[').append(sizes[i][0]).append(',').append(sizes[i][1]).append(']');
                    e.append("],s:[");
                    try (PrintWriter s = new PrintWriter(Files.newBufferedWriter(dir.resolve("sequence.txt")))) {
                        s.printf("palette: %s%nseqs %d, cels %d, fps %d, %s-endian%n", palName, nSeq, nCel, fps, be ? "big" : "little");
                        for (int i = 0; i < nSeq; i++) {
                            int[][] st = seqs.get(i);
                            s.printf("%nsequence %d: registration point (%d, %d) flags %d%n", i, reg[i][0], reg[i][1], reg[i][2]);
                            s.println("step     x     y   cel    extra   meaning");
                            e.append(i > 0 ? "," : "").append("{rx:").append(reg[i][0]).append(",ry:").append(reg[i][1]).append(",t:[");
                            for (int k = 0; k < st.length; k++) {
                                int c = st[k][2];
                                String m = c >= 0 ? "show cel " + c : c == -1 ? "end" : c == -2 ? "loop" : c == -4 ? "pause (settle point)"
                                        : c == -101 ? "sound " + st[k][3] : c <= -500 ? "script event" : "skipped";
                                s.printf("%4d %5d %5d %5d %8d   %s%n", k, st[k][0], st[k][1], c, st[k][3], m);
                                e.append(k > 0 ? "," : "").append('[').append(st[k][0]).append(',').append(st[k][1]).append(',').append(c).append(',').append(st[k][3]).append(']');
                                if (c == -101) {
                                    sndCues++;
                                    String key = arc + "|" + st[k][3];
                                    // the pre-assessment's art (THREE.RSC) takes its sounds from AThree.rsc
                                    // ("WaveDLL AThree.rsc" in PLSDescriptor.txt), not from the game's groups
                                    String partner = arc.equals("PLS_THREE") ? "PLS_ATHREE|" + st[k][3] : null;
                                    String pth = wavArc.get(key);
                                    if (pth == null && partner != null) pth = wavArc.get(partner);
                                    if (pth == null && partner == null) pth = wavAny.get(st[k][3]);
                                    if (pth != null) { sndFound++; snd.putIfAbsent(key, pth); }
                                }
                            }
                            e.append("]}");
                        }
                    }
                    e.append("]}");
                    arcs.computeIfAbsent(arc, k -> new TreeMap<>()).put(id, e.toString());
                    rep.printf("%s,%d,%d,%d,%d,%s,ok%n", arc, id, nSeq, nCel, fps, palName);
                    ok++;
                } catch (Exception ex) {
                    rep.printf("%s,%d,,,,%s,ERROR %s%n", arc, id, palName, String.valueOf(ex.getMessage()).replace(',', ';'));
                    bad++;
                }
            }
        }
        try (PrintWriter w = new PrintWriter(Files.newBufferedWriter(out.resolve("index.js")))) {
            w.println("window.ASEQ_INDEX={arcs:[");
            for (Map.Entry<String, TreeMap<Long, String>> arc : arcs.entrySet()) {
                w.print("{n:" + js(arc.getKey()) + ",r:[\n");
                for (String r : arc.getValue().values()) w.print(r + ",\n");
                w.print("]},\n");
            }
            w.print("],\nsnd:{");
            boolean first = true;
            for (Map.Entry<String, String> s : snd.entrySet()) { w.print((first ? "" : ",") + js(s.getKey()) + ":" + js(s.getValue())); first = false; }
            w.println("}};");
        }
        System.out.printf("ASEQ ok=%d failed=%d cels=%d soundCues=%d resolved=%d%n", ok, bad, cels, sndCues, sndFound);
    }
}
