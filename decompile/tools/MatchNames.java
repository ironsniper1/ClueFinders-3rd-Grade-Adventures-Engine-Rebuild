// Matches 3rd Grade functions to their 4th Grade twins (same engine, same compiler) using
// Fingerprint.java output, and writes the names to copy.
//  1. exact hash unique in both programs (>= 3 instructions)
//  2. loose hash (numbers masked) unique in both, among unmatched (>= 8 instructions)
//  3. call propagation: in a matched pair with the same exact hash, the i-th call of one is the
//     i-th call of the other. A callee pair is accepted when every vote agrees and both are unmatched.
// usage: java MatchNames.java cf3.tsv cf4.tsv out.tsv
import java.nio.file.*;
import java.util.*;

public class MatchNames {
    record F(String entry, String name, int n, String exact, String loose, List<String> calls) {}

    static Map<String, F> load(String p) throws Exception {
        Map<String, F> m = new LinkedHashMap<>();
        for (String line : Files.readAllLines(Paths.get(p)).subList(1, Files.readAllLines(Paths.get(p)).size())) {
            String[] c = line.split("\t", -1);
            m.put(c[0], new F(c[0], c[1], Integer.parseInt(c[2]), c[3], c[4], c[5].isEmpty() ? List.of() : Arrays.asList(c[5].split(","))));
        }
        return m;
    }

    static boolean same(String x3, String x4, Map<String, String> m34) {
        if (x3.startsWith("ext:") || x4.startsWith("ext:")) return x3.equals(x4);
        return x4.equals(m34.get(x3));
    }

    static Map<String, List<F>> by(Collection<F> fs, boolean exact) {
        Map<String, List<F>> m = new HashMap<>();
        for (F f : fs) m.computeIfAbsent(exact ? f.exact : f.loose, k -> new ArrayList<>()).add(f);
        return m;
    }

    public static void main(String[] a) throws Exception {
        Map<String, F> c3 = load(a[0]), c4 = load(a[1]);
        Map<String, String> m34 = new LinkedHashMap<>(), how = new HashMap<>();
        Set<String> used4 = new HashSet<>();

        for (boolean exact : new boolean[] { true, false }) {
            Map<String, List<F>> h3 = by(c3.values(), exact), h4 = by(c4.values(), exact);
            for (var e : h3.entrySet()) {
                List<F> l3 = e.getValue(), l4 = h4.get(e.getKey());
                if (l3.size() != 1 || l4 == null || l4.size() != 1) continue;
                F f3 = l3.get(0), f4 = l4.get(0);
                if (m34.containsKey(f3.entry) || used4.contains(f4.entry)) continue;
                if (f3.n < (exact ? 3 : 8)) continue;
                m34.put(f3.entry, f4.entry); used4.add(f4.entry); how.put(f3.entry, exact ? "exact" : "loose");
            }
        }
        int seed = m34.size();

        for (int round = 0; round < 50; round++) {
            Map<String, Set<String>> votes = new HashMap<>();
            for (var e : m34.entrySet()) {
                F f3 = c3.get(e.getKey()), f4 = c4.get(e.getValue());
                if (!f3.loose.equals(f4.loose) || f3.calls.size() != f4.calls.size()) continue;
                for (int i = 0; i < f3.calls.size(); i++) {
                    String x3 = f3.calls.get(i), x4 = f4.calls.get(i);
                    if (x3.startsWith("ext:") || x4.startsWith("ext:") || x3.equals("?") || x4.equals("?")) continue;
                    votes.computeIfAbsent(x3, k -> new HashSet<>()).add(x4);
                }
            }
            // 4. pairs whose code differs: align the call lists on anchors (same import, or callees
            //    already matched to each other); a single unmatched call between the same two anchors
            //    on both sides is a vote
            for (var e : m34.entrySet()) {
                F f3 = c3.get(e.getKey()), f4 = c4.get(e.getValue());
                if (f3.loose.equals(f4.loose)) continue;
                List<String> s3 = f3.calls, s4 = f4.calls;
                int n3 = s3.size(), n4 = s4.size();
                if (n3 == 0 || n4 == 0 || n3 > 400 || n4 > 400) continue;
                int[][] L = new int[n3 + 1][n4 + 1];
                for (int i = n3 - 1; i >= 0; i--) for (int j = n4 - 1; j >= 0; j--)
                    L[i][j] = same(s3.get(i), s4.get(j), m34) ? L[i + 1][j + 1] + 1 : Math.max(L[i + 1][j], L[i][j + 1]);
                int i = 0, j = 0, pi = -1, pj = -1;
                while (i <= n3 && j <= n4) {
                    boolean end = i == n3 || j == n4;
                    if (end || same(s3.get(i), s4.get(j), m34)) {
                        int ei = end ? n3 : i, ej = end ? n4 : j;
                        if (ei - pi == 2 && ej - pj == 2) {     // exactly one call between anchors on each side
                            String x3 = s3.get(pi + 1), x4 = s4.get(pj + 1);
                            if (!x3.startsWith("ext:") && !x4.startsWith("ext:") && !x3.equals("?") && !x4.equals("?") && (pi >= 0 || pj >= 0 || !end))
                                votes.computeIfAbsent(x3, k -> new HashSet<>()).add(x4);
                        }
                        if (end) break;
                        pi = i; pj = j; i++; j++;
                    } else if (L[i + 1][j] >= L[i][j + 1]) i++; else j++;
                }
            }
            int added = 0;
            Map<String, Integer> claim4 = new HashMap<>();
            for (var v : votes.entrySet()) if (v.getValue().size() == 1) claim4.merge(v.getValue().iterator().next(), 1, Integer::sum);
            for (var v : votes.entrySet()) {
                if (v.getValue().size() != 1 || m34.containsKey(v.getKey())) continue;
                String t4 = v.getValue().iterator().next();
                if (used4.contains(t4) || claim4.get(t4) != 1) continue;
                if (!c3.containsKey(v.getKey()) || !c4.containsKey(t4)) continue;
                m34.put(v.getKey(), t4); used4.add(t4); how.put(v.getKey(), "calls"); added++;
            }
            if (added == 0) break;
        }

        try (var w = Files.newBufferedWriter(Paths.get(a[2]))) {
            w.write("cf3_entry\tcf3_name\tcf4_entry\tcf4_name\tmethod\n");
            for (var e : m34.entrySet())
                w.write(e.getKey() + "\t" + c3.get(e.getKey()).name + "\t" + e.getValue() + "\t" + c4.get(e.getValue()).name + "\t" + how.get(e.getKey()) + "\n");
        }
        Map<String, Integer> tally = new TreeMap<>();
        for (String h : how.values()) tally.merge(h, 1, Integer::sum);
        System.out.printf("MATCH cf3=%d cf4=%d matched=%d (hash %d) %s%n", c3.size(), c4.size(), m34.size(), seed, tally);
    }
}
