// Pre-analysis options for the MK8DX main ELF: keep memory and time down on a 12 MB AArch64 text.
// @category MK8DX
import ghidra.app.script.GhidraScript;

public class MK8PreAnalysis extends GhidraScript {
    private void off(String name) {
        try {
            setAnalysisOption(currentProgram, name, "false");
            println("analysis option off: " + name);
        } catch (Exception e) {
            println("analysis option not found: " + name);
        }
    }

    @Override
    public void run() throws Exception {
        off("Decompiler Parameter ID");
        off("Stack");
        off("Call-Fixup Installer");
        off("Create Address Tables");
        off("Embedded Media");
        off("Function ID");
        off("Library Identification");
        off("Condense Filler Bytes");
        off("Apply Data Archives");
        off("Aggressive Instruction Finder");
    }
}
