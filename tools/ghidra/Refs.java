// Print references to the given main offsets (hex), with the function containing each reference.
//@category ZADebug
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.symbol.Reference;

public class Refs extends GhidraScript {
    private static final long BASE = 0x7100000000L;
    @Override
    public void run() throws Exception {
        for (String arg : getScriptArgs()) {
            Address a = toAddr(BASE + Long.parseUnsignedLong(arg.replaceFirst("^0x", ""), 16));
            println("refs to " + arg + ":");
            for (Reference r : getReferencesTo(a)) {
                Function f = getFunctionContaining(r.getFromAddress());
                long from = r.getFromAddress().getOffset() - BASE;
                println(String.format("  from 0x%x %s%s", from, r.getReferenceType(),
                    f != null ? String.format(" in %s (0x%x)", f.getName(), f.getEntryPoint().getOffset() - BASE) : ""));
            }
        }
    }
}
