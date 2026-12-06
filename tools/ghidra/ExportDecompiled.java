// Writes every function's decompiled C (and the address ranges it covers) to one text file, so that the game's code can be searched
// as readable code: strings, constants, calls. Run through tools/ghidra/decompile_all.py (headless, on the analysed project).
//   args: <output file> [first address] [last address]   (addresses in hex; default: all functions)
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;
import java.io.BufferedWriter;
import java.io.File;
import java.nio.file.Files;

public class ExportDecompiled extends GhidraScript {
    @Override
    protected void run() throws Exception {
        String[] args = getScriptArgs();
        File out = new File(args[0]);
        long first = args.length > 1 ? Long.parseLong(args[1], 16) : 0;
        long last = args.length > 2 ? Long.parseLong(args[2], 16) : Long.MAX_VALUE;
        DecompInterface decompiler = new DecompInterface();
        decompiler.openProgram(currentProgram);
        int done = 0, failed = 0;
        try (BufferedWriter writer = Files.newBufferedWriter(out.toPath())) {
            FunctionIterator functions = currentProgram.getFunctionManager().getFunctions(true);
            while (functions.hasNext() && !monitor.isCancelled()) {
                Function function = functions.next();
                long at = function.getEntryPoint().getOffset();
                if (at < first || at > last) continue;
                DecompileResults results = decompiler.decompileFunction(function, 30, monitor);
                writer.write("// ==== " + function.getName() + " @ 0x" + Long.toHexString(at) + " size " + function.getBody().getNumAddresses() + "\n");
                if (results != null && results.decompileCompleted() && results.getDecompiledFunction() != null) {
                    writer.write(results.getDecompiledFunction().getC());
                    done++;
                } else {
                    writer.write("// (not decompiled)\n");
                    failed++;
                }
                writer.write("\n");
                if (done % 500 == 0) writer.flush();
            }
        }
        println("Decompiled " + done + " functions, " + failed + " failed, into " + out);
    }
}
