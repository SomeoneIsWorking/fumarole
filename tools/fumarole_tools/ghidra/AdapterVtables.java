// Dumps the adapter vtables of Valve's 32-bit steamclient.dll for adapter_specs.py: every entry of
// its {factory, version, family, 0} interface tables, the engine getters whose results the factory
// stores in each adapter field, and each slot's instructions up to its first ret or jmp; then the
// ISteamClient adapters, which register as {version, factory} pairs from static initialisers.
// Run on an analysed import: analyzeHeadless <dir> <project> -process steamclient.dll -noanalysis
// -readOnly -scriptPath tools/fumarole_tools/ghidra -postScript AdapterVtables.java <out.txt>
import ghidra.app.decompiler.*;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import java.io.*;
import java.util.*;
import java.util.regex.*;

public class AdapterVtables extends GhidraScript {
    private DecompInterface decomp;
    private Memory mem;

    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        mem = currentProgram.getMemory();
        decomp = new DecompInterface();
        decomp.openProgram(currentProgram);
        try (PrintWriter out = new PrintWriter(new FileWriter(args[0]))) {
            for (MemoryBlock b : mem.getBlocks()) {
                if (b.isExecute() || !b.isInitialized()) continue;
                for (Address e = b.getStart(); e.compareTo(b.getEnd().subtract(16)) < 0; e = e.add(4)) {
                    if (isEntry(e)) {
                        scan(e, out);
                        out.flush();
                    }
                }
            }
            clients(out);
        }
    }

    // `push "SteamClientNNN"; push factory; mov ecx,registry; call register`, where the factory
    // returns a static object whose first word is the adapter vtable.
    private void clients(PrintWriter out) throws Exception {
        byte[] stem = "SteamClient0".getBytes();
        Address s = mem.findBytes(mem.getMinAddress(), stem, null, true, monitor);
        while (s != null) {
            String version = cstr(s);
            if (version != null && version.matches("SteamClient\\d{3}")) {
                for (Address at : pushesOf(s)) {
                    Instruction push = getInstructionAt(at);
                    if (push == null || !push.getMnemonicString().equals("PUSH")) continue;
                    Instruction next = push.getNext();
                    if (next == null || next.getScalar(0) == null) continue;
                    Address fac = toAddr(next.getScalar(0).getUnsignedValue());
                    Function f = getFunctionAt(fac);
                    if (f == null) f = createFunction(fac, null);
                    String c = decomp.decompileFunction(f, 60, monitor).getDecompiledFunction().getC();
                    Matcher m = Pattern.compile("return &PTR_[A-Za-z_]*?([0-9a-f]{8});").matcher(c);
                    if (!m.find()) continue;
                    Address vt = ptr(toAddr(Long.parseLong(m.group(1), 16)));
                    out.printf("%s factory %s vtable %s fields%n", version, fac, vt);
                    slots(vt, out);
                    out.flush();
                }
            }
            s = mem.findBytes(s.add(1), stem, null, true, monitor);
        }
    }

    // Every `push imm32` of the address, found by its bytes: not every initialiser was disassembled.
    private List<Address> pushesOf(Address target) throws Exception {
        byte[] code = new byte[5];
        code[0] = 0x68;
        for (int k = 0; k < 4; k++) code[k + 1] = (byte) (target.getOffset() >> (8 * k));
        List<Address> found = new ArrayList<>();
        Address at = mem.findBytes(mem.getMinAddress(), code, null, true, monitor);
        while (at != null) {
            if (exec(at)) {
                if (getInstructionAt(at) == null) disassemble(at);
                found.add(at);
            }
            at = mem.findBytes(at.add(1), code, null, true, monitor);
        }
        return found;
    }

    private Address ptr(Address a) throws Exception {
        return toAddr(mem.getInt(a) & 0xffffffffL);
    }

    private boolean exec(Address a) {
        MemoryBlock b = mem.getBlock(a);
        return b != null && b.isExecute();
    }

    private String cstr(Address a) throws Exception {
        if (!mem.contains(a)) return null;
        StringBuilder sb = new StringBuilder();
        for (int c = 0; c < 64; c++) {
            byte b = mem.getByte(a.add(c));
            if (b == 0) return sb.toString();
            if (b < 32 || b > 126) return null;
            sb.append((char) b);
        }
        return null;
    }

    private boolean isEntry(Address e) {
        try {
            String n = cstr(ptr(e));
            String fam = cstr(ptr(e.add(4)));
            return n != null && n.matches("(?i)steam[A-Za-z_]*\\d{3}|STEAMCONTROLLER_INTERFACE_VERSION")
                    && fam != null && fam.matches("[A-Za-z]+") && mem.getInt(e.add(8)) == 0 && e.compareTo(mem.getMinAddress().add(4)) > 0
                    && exec(ptr(e.subtract(4)));
        } catch (Exception x) {
            return false;
        }
    }

    private void scan(Address entry, PrintWriter out) throws Exception {
        String version = cstr(ptr(entry));
        Address fac = ptr(entry.subtract(4));
        Function f = getFunctionAt(fac);
        if (f == null) f = createFunction(fac, null);
        DecompileResults r = decomp.decompileFunction(f, 60, monitor);
        String c = r.getDecompiledFunction().getC();
        Matcher m = Pattern.compile("= &PTR_[A-Za-z]+_([0-9a-f]{8});").matcher(c);
        if (!m.find()) { out.printf("%s novtable factory %s%n", version, fac); return; }
        Address vt = toAddr(Long.parseLong(m.group(1), 16));
        Map<String, String> getter = new HashMap<>();
        Matcher g = Pattern.compile("(\\w+) = \\(\\*\\*\\(code \\*\\*\\)\\(\\*\\w+ \\+ (\\w+)\\)\\)").matcher(c);
        while (g.find()) getter.put(g.group(1), g.group(2));
        StringBuilder fields = new StringBuilder();
        Matcher a = Pattern.compile("\\w+\\[(\\d+)\\] = (\\w+);").matcher(c);
        while (a.find()) {
            fields.append(' ').append(Integer.parseInt(a.group(1)) * 4).append('=')
                  .append(getter.getOrDefault(a.group(2), "?"));
        }
        out.printf("%s factory %s vtable %s fields%s%n", version, fac, vt, fields);
        slots(vt, out);
    }

    private void slots(Address vt, PrintWriter out) throws Exception {
        for (int slot = 0; slot < 250; slot++) {
            Address sa = vt.add(4L * slot);
            if (slot > 0 && getReferencesTo(sa).length > 0) break;
            Address t = ptr(sa);
            if (!exec(t)) break;
            out.printf("  %d %s:%s%n", slot, t, body(t));
        }
    }

    private String body(Address t) throws Exception {
        StringBuilder sb = new StringBuilder();
        Instruction ins = getInstructionAt(t);
        if (ins == null) {
            disassemble(t);
            ins = getInstructionAt(t);
        }
        for (int n = 0; ins != null && n < 200; n++) {
            sb.append(" | ").append(ins.toString());
            if (ins.getMnemonicString().equals("PUSH") && ins.getScalar(0) != null) {
                String text = cstr(toAddr(ins.getScalar(0).getUnsignedValue()));
                if (text != null && text.length() > 1) sb.append(" \"").append(text).append('"');
            }
            String mn = ins.getMnemonicString();
            if (mn.equals("RET") || mn.equals("JMP")) break;
            ins = ins.getNext();
        }
        return sb.toString();
    }
}
