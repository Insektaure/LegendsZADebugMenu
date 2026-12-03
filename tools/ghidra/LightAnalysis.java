// Pre-script: turn off the slow, mostly single-threaded analyzers before auto-analysis.
// Functions we need are decompiled later on demand (DecompileParallel.java).
//@category ZADebug

import ghidra.app.script.GhidraScript;

public class LightAnalysis extends GhidraScript {
    private static final String[] OFF = {
        "Decompiler Parameter ID",
        "Decompiler Switch Analysis",
        "Aggressive Instruction Finder",
        "Call Convention ID",
        "Function ID",
        "Library Identification",
        "Embedded Media",
        "Variadic Function Signature Override",
        "Condense Filler Bytes",
    };

    @Override
    public void run() throws Exception {
        for (String name : OFF) {
            try {
                setAnalysisOption(currentProgram, name, "false");
                println("disabled analyzer: " + name);
            } catch (Exception e) {
                println("no analyzer named: " + name);
            }
        }
    }
}
