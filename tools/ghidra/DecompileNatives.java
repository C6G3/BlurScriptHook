
// Defines every native function listed in native_addresses.txt, names the Lua C API
// from lua_api.txt and decompiles the natives into one text file.
// Usage: -postScript DecompileNatives.java <folder with the lists> <output file>
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileOptions;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.app.cmd.function.ApplyFunctionSignatureCmd;
import ghidra.app.util.parser.FunctionSignatureParser;
import ghidra.program.model.address.Address;
import ghidra.program.model.data.FunctionDefinitionDataType;
import ghidra.program.model.listing.Function;
import ghidra.program.model.symbol.SourceType;

import java.io.BufferedWriter;
import java.io.FileWriter;
import java.io.PrintWriter;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;

public class DecompileNatives extends GhidraScript {
    private Function functionAt(Address at, String name) throws Exception {
        Function f = getFunctionAt(at);
        if (f == null) {
            Function owner = getFunctionContaining(at);
            if (owner != null && !owner.getEntryPoint().equals(at)) {
                // The table entry points into code Ghidra glued to the function before it.
                Address ownerEntry = owner.getEntryPoint();
                removeFunction(owner);
                disassemble(at);
                f = createFunction(at, name);
                disassemble(ownerEntry);
                createFunction(ownerEntry, null);
            } else {
                disassemble(at);
                f = createFunction(at, name);
            }
        }
        return f != null ? f : getFunctionAt(at);
    }

    @Override
    protected void run() throws Exception {
        Path folder = Path.of(getScriptArgs()[0]);
        List<String> api = Files.readAllLines(folder.resolve("lua_api.txt"));
        FunctionSignatureParser parser = new FunctionSignatureParser(currentProgram.getDataTypeManager(), null);
        for (String line : api) {
            String[] part = line.split("\\|");
            Address at = toAddr(Long.parseLong(part[0], 16));
            Function f = functionAt(at, part[1]);
            if (f == null) {
                println("no function for " + part[1]);
                continue;
            }
            f.setName(part[1], SourceType.USER_DEFINED);
            FunctionDefinitionDataType signature = parser.parse(f.getSignature(), part[2]);
            new ApplyFunctionSignatureCmd(at, signature, SourceType.USER_DEFINED).applyTo(currentProgram, monitor);
            f.setCallingConvention("__cdecl");
        }

        List<String> natives = Files.readAllLines(folder.resolve("native_addresses.txt"));
        FunctionDefinitionDataType nativeSignature = null;
        for (String line : natives) {
            Address at = toAddr(Long.parseLong(line.substring(0, 8), 16));
            Function f = functionAt(at, null);
            if (f == null) {
                println("could not create " + line);
                continue;
            }
            nativeSignature = parser.parse(null, "int native_function(void *L)");
            new ApplyFunctionSignatureCmd(at, nativeSignature, SourceType.USER_DEFINED).applyTo(currentProgram, monitor);
            f.setCallingConvention("__cdecl");
            f.setName("native_" + line.substring(0, 8), SourceType.USER_DEFINED);
        }

        DecompInterface ifc = new DecompInterface();
        ifc.setOptions(new DecompileOptions());
        ifc.openProgram(currentProgram);
        int done = 0, failed = 0;
        try (PrintWriter w = new PrintWriter(new BufferedWriter(new FileWriter(getScriptArgs()[1]), 1 << 20))) {
            for (String line : natives) {
                if (monitor.isCancelled())
                    break;
                Address at = toAddr(Long.parseLong(line.substring(0, 8), 16));
                Function f = getFunctionAt(at);
                w.println("// ==== " + line.substring(9) + " @ " + line.substring(0, 8));
                if (f == null) {
                    w.println("// no function");
                    ++failed;
                    continue;
                }
                DecompileResults r = ifc.decompileFunction(f, 60, monitor);
                if (r.decompileCompleted())
                    w.println(r.getDecompiledFunction().getC());
                else {
                    w.println("// decompile failed: " + r.getErrorMessage());
                    ++failed;
                }
                if (++done % 200 == 0)
                    println("decompiled " + done + " / " + natives.size());
            }
        }
        println("done: " + done + " natives, " + failed + " failed");
    }
}
