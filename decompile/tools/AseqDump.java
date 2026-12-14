// Prints the header bytes of the smallest ASEQ for each of the given frame counts.
// usage: java AseqDump.java <extracted dir> <frameCount>...
import java.nio.file.*;
import java.util.*;
import java.util.stream.*;

public class AseqDump {
    public static void main(String[] a) throws Exception {
        List<Path> files;
        try (Stream<Path> s = Files.walk(Paths.get(a[0]))) {
            files = s.filter(p -> p.toString().endsWith(".aseq")).collect(Collectors.toList());
        }
        for (int i = 1; i < a.length; i++) {
            int want = Integer.parseInt(a[i]);
            Path best = null; long bestLen = Long.MAX_VALUE;
            for (Path p : files) {
                byte[] h = new byte[4];
                try (var in = Files.newInputStream(p)) { in.read(h); }
                int n = (h[2] & 0xff) | (h[3] & 0xff) << 8;
                long len = Files.size(p);
                if (n == want && len < bestLen) { best = p; bestLen = len; }
            }
            if (best == null) continue;
            byte[] b = Files.readAllBytes(best);
            System.out.printf("== frames=%d %s len=%d%n", want, best, b.length);
            for (int o = 0; o < Math.min(0x100, b.length); o += 16) {
                StringBuilder sb = new StringBuilder(String.format("   %03X ", o));
                for (int k = o; k < Math.min(o + 16, b.length); k++) sb.append(String.format(" %02X", b[k]));
                System.out.println(sb);
            }
        }
    }
}
