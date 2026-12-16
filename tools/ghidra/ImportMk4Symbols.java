// Headless twin of ImportMk4Symbols.py: import an OpenMK4 symbols CSV
// into the current Ghidra program. Java because stock headless Ghidra has
// no Python unless launched through PyGhidra.
// Args: <symbols.csv>
//@category OpenMK4

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.CodeUnit;
import ghidra.program.model.symbol.SourceType;

import java.io.BufferedReader;
import java.io.FileReader;
import java.util.ArrayList;
import java.util.List;

public class ImportMk4Symbols extends GhidraScript {

    // Minimal RFC 4180 row parser (quoted fields, "" escapes).
    static List<String> parseRow(String line) {
        List<String> out = new ArrayList<>();
        StringBuilder cur = new StringBuilder();
        boolean quoted = false;
        for (int k = 0; k < line.length(); k++) {
            char c = line.charAt(k);
            if (quoted) {
                if (c == '"') {
                    if (k + 1 < line.length() && line.charAt(k + 1) == '"') {
                        cur.append('"');
                        k++;
                    } else {
                        quoted = false;
                    }
                } else {
                    cur.append(c);
                }
            } else if (c == '"') {
                quoted = true;
            } else if (c == ',') {
                out.add(cur.toString());
                cur.setLength(0);
            } else {
                cur.append(c);
            }
        }
        out.add(cur.toString());
        return out;
    }

    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length < 1) {
            println("OpenMK4: usage -postScript ImportMk4Symbols.java <symbols.csv>");
            return;
        }
        List<String> lines = new ArrayList<>();
        try (BufferedReader r = new BufferedReader(new FileReader(args[0]))) {
            for (String l; (l = r.readLine()) != null;) lines.add(l);
        }
        String header = lines.isEmpty() ? "" : lines.get(0);
        String exeHash = currentProgram.getExecutableSHA256();
        if (header.startsWith("#") && exeHash != null && !exeHash.isEmpty()
                && !header.toLowerCase().contains(exeHash.toLowerCase())) {
            println("OpenMK4: ABORT - CSV was made for a different executable:");
            println("  " + header);
            return;
        }
        int named = 0, commented = 0;
        for (String line : lines) {
            if (line.startsWith("#") || line.startsWith("address,")) continue;
            List<String> f = parseRow(line);
            if (f.size() < 5) continue;
            Address addr = currentProgram.getAddressFactory()
                .getDefaultAddressSpace().getAddress(Long.parseLong(f.get(0), 16));
            String name = f.get(1).trim(), kind = f.get(2).trim();
            String conf = f.get(3).trim(), note = f.get(4).trim();
            String plate = conf.isEmpty() ? note : note + " [" + conf + "]";
            switch (kind) {
                case "func":
                case "thunk": {
                    var fn = getFunctionAt(addr);
                    if (fn == null) fn = createFunction(addr, name.isEmpty() ? null : name);
                    if (fn != null && !name.isEmpty()) {
                        fn.setName(name, SourceType.USER_DEFINED);
                        named++;
                    }
                    if (!note.isEmpty()) setPlateComment(addr, plate);
                    break;
                }
                case "data":
                case "patch": {
                    if (!name.isEmpty()) {
                        createLabel(addr, name, true, SourceType.USER_DEFINED);
                        named++;
                    }
                    if (!note.isEmpty()) setPlateComment(addr, plate);
                    break;
                }
                case "comment": {
                    CodeUnit cu = currentProgram.getListing().getCodeUnitAt(addr);
                    if (cu != null && !note.isEmpty()) {
                        cu.setComment(CodeUnit.EOL_COMMENT, note);
                        commented++;
                    }
                    break;
                }
                default:
                    break;
            }
        }
        println("OpenMK4: named " + named + " symbols, added " + commented + " comments");
    }
}
