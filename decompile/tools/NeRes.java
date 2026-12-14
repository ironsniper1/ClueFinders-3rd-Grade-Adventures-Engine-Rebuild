import java.io.*;
import java.nio.file.*;
import java.util.*;

/**
 * Lists and extracts the resources of a 16-bit NE file (resource-only DLLs such as CURSORS.RSC, THREE.RSC).
 *   java NeRes.java <file> [outDir]
 * Prints "type id size" per resource; with outDir writes <outDir>/<type>/<id>.bin and index.csv.
 * Integer types are written by their Windows name (1 CURSOR, 2 BITMAP, 3 ICON, 12 GROUP_CURSOR...) or as their number.
 */
public class NeRes {
    static final Map<Integer, String> STD = Map.ofEntries(
        Map.entry(1, "CURSOR"), Map.entry(2, "BITMAP"), Map.entry(3, "ICON"), Map.entry(4, "MENU"),
        Map.entry(5, "DIALOG"), Map.entry(6, "STRING"), Map.entry(7, "FONTDIR"), Map.entry(8, "FONT"),
        Map.entry(9, "ACCELERATOR"), Map.entry(10, "RCDATA"), Map.entry(12, "GROUP_CURSOR"),
        Map.entry(14, "GROUP_ICON"), Map.entry(16, "VERSION"));

    public static void main(String[] a) throws Exception {
        byte[] b = Files.readAllBytes(Path.of(a[0]));
        int ne = u32(b, 0x3C);
        if (b[ne] != 'N' || b[ne + 1] != 'E') throw new IllegalArgumentException("not NE");
        int rt = ne + u16(b, ne + 0x24);
        int shift = u16(b, rt);
        int p = rt + 2;
        Path out = a.length > 1 ? Path.of(a[1]) : null;
        PrintWriter csv = null;
        if (out != null) { Files.createDirectories(out); csv = new PrintWriter(Files.newBufferedWriter(out.resolve("index.csv"))); csv.println("type,id,offset,size"); }
        Map<String, Integer> counts = new TreeMap<>();
        while (true) {
            int t = u16(b, p); if (t == 0) break;
            int n = u16(b, p + 2); p += 8;
            String type = (t & 0x8000) != 0 ? STD.getOrDefault(t & 0x7FFF, String.valueOf(t & 0x7FFF)) : pstr(b, rt + t);
            for (int i = 0; i < n; i++, p += 12) {
                int off = u16(b, p) << shift, len = u16(b, p + 2) << shift, id = u16(b, p + 6);
                String name = (id & 0x8000) != 0 ? String.valueOf(id & 0x7FFF) : pstr(b, rt + id);
                counts.merge(type, 1, Integer::sum);
                if (out == null) { System.out.println(type + " " + name + " " + len); continue; }
                Path d = out.resolve(type.replaceAll("[^A-Za-z0-9_.-]", "_"));
                Files.createDirectories(d);
                int real = Math.min(len, b.length - off);
                Files.write(d.resolve(name.replaceAll("[^A-Za-z0-9_.-]", "_") + ".bin"), Arrays.copyOfRange(b, off, off + real));
                csv.println(type + "," + name + "," + off + "," + real);
            }
        }
        if (csv != null) csv.close();
        System.out.println("TYPES " + counts);
    }
    static int u16(byte[] b, int o) { return (b[o] & 0xFF) | (b[o + 1] & 0xFF) << 8; }
    static int u32(byte[] b, int o) { return u16(b, o) | u16(b, o + 2) << 16; }
    static String pstr(byte[] b, int o) { return new String(b, o + 1, b[o] & 0xFF, java.nio.charset.StandardCharsets.ISO_8859_1); }
}
