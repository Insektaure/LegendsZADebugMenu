// Decompile a list of functions in parallel, one decompiler per thread.
// Args: <file with one main offset (hex) per line> <output dir> [threads]
// Offsets are relative to main (image base 0x7100000000 is added). Each function goes to <out>/<offset>.c;
// lines starting with '#' are ignored. Functions are created at offsets that don't have one yet.
//@category ZADebug

import java.io.File;
import java.io.PrintWriter;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;
import java.util.concurrent.atomic.AtomicInteger;

import ghidra.app.cmd.function.CreateFunctionCmd;
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileOptions;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.util.task.TaskMonitor;

public class DecompileParallel extends GhidraScript {
    private static final long BASE = 0x7100000000L;

    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        File list = new File(args[0]);
        File out = new File(args[1]);
        int threads = args.length > 2 ? Integer.parseInt(args[2]) : Runtime.getRuntime().availableProcessors();
        out.mkdirs();

        List<Function> funcs = new ArrayList<>();
        for (String line : Files.readAllLines(list.toPath())) {
            line = line.trim();
            if (line.isEmpty() || line.startsWith("#")) continue;
            String tok = line.split("\\s+")[0];
            if (tok.contains("-")) {  // range: every function whose entry lies in [a, b)
                String[] ab = tok.split("-");
                long a0 = Long.parseUnsignedLong(ab[0].replaceFirst("^0x", ""), 16);
                long b0 = Long.parseUnsignedLong(ab[1].replaceFirst("^0x", ""), 16);
                for (Function f : currentProgram.getFunctionManager().getFunctions(
                        new ghidra.program.model.address.AddressSet(toAddr(BASE + a0), toAddr(BASE + b0 - 1)), true))
                    if (!funcs.contains(f)) funcs.add(f);
                continue;
            }
            long off = Long.parseUnsignedLong(tok.replaceFirst("^0x", ""), 16);
            Address a = toAddr(BASE + off);
            Function f = getFunctionContaining(a);
            if (f == null) {
                new CreateFunctionCmd(a).applyTo(currentProgram, monitor);
                f = getFunctionAt(a);
            }
            if (f == null) { println("no function at " + line); continue; }
            if (!funcs.contains(f)) funcs.add(f);
        }

        AtomicInteger done = new AtomicInteger();
        ExecutorService pool = Executors.newFixedThreadPool(threads);
        ThreadLocal<DecompInterface> dec = ThreadLocal.withInitial(() -> {
            DecompInterface d = new DecompInterface();
            d.setOptions(new DecompileOptions());
            d.toggleCCode(true);
            d.toggleSyntaxTree(true);
            d.setSimplificationStyle("decompile");
            d.openProgram(currentProgram);
            return d;
        });
        List<Future<?>> jobs = new ArrayList<>();
        for (Function f : funcs) {
            jobs.add(pool.submit(() -> {
                DecompileResults r = dec.get().decompileFunction(f, 120, TaskMonitor.DUMMY);
                long off = f.getEntryPoint().getOffset() - BASE;
                String name = String.format("%x", off);
                try (PrintWriter w = new PrintWriter(new File(out, name + ".c"))) {
                    w.printf("// %s @ main+0x%s (size %d)%n", f.getName(), name, f.getBody().getNumAddresses());
                    if (r != null && r.decompileCompleted())
                        w.print(r.getDecompiledFunction().getC());
                    else
                        w.println("// decompile failed: " + (r == null ? "null" : r.getErrorMessage()));
                } catch (Exception e) {
                    println("write failed for " + name + ": " + e);
                }
                int n = done.incrementAndGet();
                if (n % 50 == 0) println("decompiled " + n + "/" + funcs.size());
                return null;
            }));
        }
        for (Future<?> j : jobs) j.get();
        pool.shutdown();
        println("decompiled " + done.get() + " functions with " + threads + " threads into " + out);
    }
}
