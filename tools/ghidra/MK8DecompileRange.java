// Decompile every function whose entry lies in [start, end) (main offsets) into one C file.
// args: <out.c> <hex start> <hex end>
// @category MK8DX
import java.io.PrintWriter;

import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;

public class MK8DecompileRange extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        long base = 0x7100000000L;
        long start = Long.parseUnsignedLong(args[1], 16), end = Long.parseUnsignedLong(args[2], 16);
        DecompInterface di = new DecompInterface();
        di.openProgram(currentProgram);
        int n = 0;
        try (PrintWriter out = new PrintWriter(args[0])) {
            FunctionIterator it = currentProgram.getFunctionManager().getFunctions(toAddr(base + start), true);
            while (it.hasNext() && !monitor.isCancelled()) {
                Function f = it.next();
                long off = f.getEntryPoint().getOffset() - base;
                if (off >= end)
                    break;
                DecompileResults r = di.decompileFunction(f, 60, monitor);
                out.printf("// ===== main+%X %s =====%n", off, f.getName());
                out.println(r.decompileCompleted() ? r.getDecompiledFunction().getC() : "// decompile failed");
                n++;
            }
        }
        di.dispose();
        println("decompiled " + n + " functions");
    }
}
