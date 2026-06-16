#include <iostream>
#include <fstream>
#include <string>
#include <unordered_map>
#include <bitset>
#include <cctype>

using namespace std;

// Helper to remove whitespace and carriage returns
string trim(const string& str) {
    size_t first = str.find_first_not_of(" \t\r\n");
    if (string::npos == first) return "";
    size_t last = str.find_last_not_of(" \t\r\n");
    return str.substr(first, (last - first + 1));
}

// Maps computation mnemonics to their 7-bit binary representation
string getComp(string c) {
    if (c == "0") return "0101010";
    if (c == "1") return "0111111";
    if (c == "-1") return "0111010";
    if (c == "D") return "0001100";
    if (c == "A") return "0110000";
    if (c == "M") return "1110000";
    if (c == "!D") return "0001101";
    if (c == "!A") return "0110001";
    if (c == "!M") return "1110001";
    if (c == "-D") return "0001111";
    if (c == "-A") return "0110011";
    if (c == "-M") return "1110011";
    if (c == "D+1") return "0011111";
    if (c == "A+1") return "0110111";
    if (c == "M+1") return "1110111";
    if (c == "D-1") return "0001110";
    if (c == "A-1") return "0110010";
    if (c == "M-1") return "1110010";
    if (c == "D+A") return "0000010";
    if (c == "D+M") return "1000010";
    if (c == "D-A") return "0010011";
    if (c == "D-M") return "1010011";
    if (c == "A-D") return "0000111";
    if (c == "M-D") return "1000111";
    if (c == "D&A") return "0000000";
    if (c == "D&M") return "1000000";
    if (c == "D|A") return "0010101";
    if (c == "D|M") return "1010101";
    return "0000000";
}

// Maps destination mnemonics to their 3-bit binary representation
string getDest(string d) {
    string res = "000";
    if (d.find('M') != string::npos) res[2] = '1';
    if (d.find('D') != string::npos) res[1] = '1';
    if (d.find('A') != string::npos) res[0] = '1';
    return res;
}

// Maps jump mnemonics to their 3-bit binary representation
string getJump(string j) {
    if (j == "JGT") return "001";
    if (j == "JEQ") return "010";
    if (j == "JGE") return "011";
    if (j == "JLT") return "100";
    if (j == "JNE") return "101";
    if (j == "JLE") return "110";
    if (j == "JMP") return "111";
    return "000";
}

int main(int argc, char* argv[]) {
    if (argc != 2) {
        cerr << "Usage: " << argv[0] << " <file.asm>\n";
        return 1;
    }

    string inputFile = argv[1];
    string outputFile = inputFile.substr(0, inputFile.find_last_of('.')) + ".hack";
    
    // Initialize symbol table with predefined symbols
    unordered_map<string, int> symbols = {
        {"SP", 0}, {"LCL", 1}, {"ARG", 2}, {"THIS", 3}, {"THAT", 4},
        {"R0", 0}, {"R1", 1}, {"R2", 2}, {"R3", 3}, {"R4", 4}, {"R5", 5},
        {"R6", 6}, {"R7", 7}, {"R8", 8}, {"R9", 9}, {"R10", 10},
        {"R11", 11}, {"R12", 12}, {"R13", 13}, {"R14", 14}, {"R15", 15},
        {"SCREEN", 16384}, {"KBD", 24576}
    };

    ifstream in1(inputFile);
    if (!in1.is_open()) {
        cerr << "Error opening input file.\n";
        return 1;
    }

    string line;
    int romAddress = 0;

    // --- Pass 1: Record Label Declarations ---
    while (getline(in1, line)) {
        line = trim(line.substr(0, line.find("//"))); // Remove comments
        if (line.empty()) continue;
        
        if (line[0] == '(' && line.back() == ')') {
            string label = line.substr(1, line.size() - 2);
            symbols[label] = romAddress;
        } else {
            romAddress++;
        }
    }
    in1.close();

    // --- Pass 2: Parse and Translate Instructions ---
    ifstream in2(inputFile);
    ofstream out(outputFile);
    int ramAddress = 16;

    while (getline(in2, line)) {
        line = trim(line.substr(0, line.find("//")));
        if (line.empty() || line[0] == '(') continue;

        if (line[0] == '@') { 
            // A-Instruction
            string value = line.substr(1);
            int num;
            if (isdigit(value[0])) {
                num = stoi(value);
            } else {
                if (symbols.find(value) == symbols.end()) {
                    symbols[value] = ramAddress++;
                }
                num = symbols[value];
            }
            out << bitset<16>(num).to_string() << "\n";
        } else { 
            // C-Instruction
            string dest = "null", comp = "", jump = "null";
            size_t eqPos = line.find('=');
            size_t semiPos = line.find(';');

            if (eqPos != string::npos) {
                dest = line.substr(0, eqPos);
                comp = line.substr(eqPos + 1, semiPos - eqPos - 1);
            } else {
                comp = line.substr(0, semiPos);
            }

            if (semiPos != string::npos) {
                jump = line.substr(semiPos + 1);
            }

            out << "111" << getComp(comp) << getDest(dest) << getJump(jump) << "\n";
        }
    }

    in2.close();
    out.close();
    cout << "Compilation successful: " << outputFile << "\n";
    return 0;
}