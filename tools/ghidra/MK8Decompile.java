// Decompile functions by main offset and write C to a file.
// args: <out.c> <hex offset> [<hex offset> ...]   (offset = address - 0x7100000000)
// @category MK8DX
import java.io.PrintWriter;

import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;

public class MK8Decompile extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        DecompInterface di = new DecompInterface();
        di.openProgram(currentProgram);
        long base = 0x7100000000L;
        try (PrintWriter out = new PrintWriter(args[0])) {
            for (int i = 1; i < args.length; i++) {
                long off = Long.parseUnsignedLong(args[i].replace("0x", ""), 16);
                Address a = toAddr(base + off);
                Function f = getFunctionContaining(a);
                if (f == null) {
                    disassemble(a);
                    f = createFunction(a, null);
                }
                if (f == null) {
                    out.printf("// main+%X: no function%n%n", off);
                    continue;
                }
                long fo = f.getEntryPoint().getOffset() - base;
                DecompileResults r = di.decompileFunction(f, 120, monitor);
                out.printf("// ===== main+%X (asked main+%X) %s =====%n", fo, off, f.getName());
                out.println(r.decompileCompleted() ? r.getDecompiledFunction().getC() : "// decompile failed: " + r.getErrorMessage());
                out.println();
            }
        }
        di.dispose();
    }
}
