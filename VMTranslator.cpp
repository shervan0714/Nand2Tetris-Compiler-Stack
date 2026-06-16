#include <iostream>
#include <fstream>
#include <string>
#include <sstream>
#include <vector>
#include <algorithm>

using namespace std;

class CodeWriter {
private:
    ofstream out;
    string fileName;
    string currentFunction;
    int labelCount;
    int callCount;

    // Helper to advance the Stack Pointer
    void incSP() { out << "@SP\nM=M+1\n"; }
    
    // Helper to decrement the Stack Pointer
    void decSP() { out << "@SP\nAM=M-1\n"; }

public:
    CodeWriter(string outputFile) {
        out.open(outputFile);
        labelCount = 0;
        callCount = 0;
        currentFunction = "Sys.init";
    }

    ~CodeWriter() {
        out.close();
    }

    void setFileName(string name) {
        fileName = name;
    }

    void writeInit() {
        out << "// Bootstrap code\n";
        out << "@256\nD=A\n@SP\nM=D\n";
        writeCall("Sys.init", 0);
    }

    void writeArithmetic(string command) {
        out << "// " << command << "\n";
        if (command == "add" || command == "sub" || command == "and" || command == "or") {
            decSP();
            out << "D=M\n";
            decSP();
            if (command == "add") out << "M=M+D\n";
            else if (command == "sub") out << "M=M-D\n";
            else if (command == "and") out << "M=M&D\n";
            else if (command == "or") out << "M=M|D\n";
            incSP();
        } else if (command == "neg" || command == "not") {
            decSP();
            if (command == "neg") out << "M=-M\n";
            else if (command == "not") out << "M=!M\n";
            incSP();
        } else if (command == "eq" || command == "gt" || command == "lt") {
            string jump = (command == "eq") ? "JEQ" : (command == "gt") ? "JGT" : "JLT";
            string labelTrue = "COMP_TRUE_" + to_string(labelCount);
            string labelEnd = "COMP_END_" + to_string(labelCount);
            labelCount++;

            decSP();
            out << "D=M\n";
            decSP();
            out << "D=M-D\n";
            out << "@" << labelTrue << "\n";
            out << "D;" << jump << "\n";
            out << "@SP\nA=M\nM=0\n"; // False (0)
            out << "@" << labelEnd << "\n";
            out << "0;JMP\n";
            out << "(" << labelTrue << ")\n";
            out << "@SP\nA=M\nM=-1\n"; // True (-1)
            out << "(" << labelEnd << ")\n";
            incSP();
        }
    }

    void writePushPop(string command, string segment, int index) {
        out << "// " << command << " " << segment << " " << index << "\n";
        if (command == "push") {
            if (segment == "constant") {
                out << "@" << index << "\nD=A\n@SP\nA=M\nM=D\n";
            } else if (segment == "local" || segment == "argument" || segment == "this" || segment == "that") {
                string reg = (segment == "local") ? "LCL" : (segment == "argument") ? "ARG" : (segment == "this") ? "THIS" : "THAT";
                out << "@" << index << "\nD=A\n@" << reg << "\nA=M+D\nD=M\n@SP\nA=M\nM=D\n";
            } else if (segment == "temp") {
                out << "@" << (5 + index) << "\nD=M\n@SP\nA=M\nM=D\n";
            } else if (segment == "pointer") {
                out << "@" << (3 + index) << "\nD=M\n@SP\nA=M\nM=D\n";
            } else if (segment == "static") {
                out << "@" << fileName << "." << index << "\nD=M\n@SP\nA=M\nM=D\n";
            }
            incSP();
        } else if (command == "pop") {
            if (segment == "local" || segment == "argument" || segment == "this" || segment == "that") {
                string reg = (segment == "local") ? "LCL" : (segment == "argument") ? "ARG" : (segment == "this") ? "THIS" : "THAT";
                out << "@" << index << "\nD=A\n@" << reg << "\nD=M+D\n@R13\nM=D\n";
                decSP();
                out << "D=M\n@R13\nA=M\nM=D\n";
            } else if (segment == "temp") {
                decSP();
                out << "D=M\n@" << (5 + index) << "\nM=D\n";
            } else if (segment == "pointer") {
                decSP();
                out << "D=M\n@" << (3 + index) << "\nM=D\n";
            } else if (segment == "static") {
                decSP();
                out << "D=M\n@" << fileName << "." << index << "\nM=D\n";
            }
        }
    }

    void writeLabel(string label) {
        out << "(" << currentFunction << "$" << label << ")\n";
    }

    void writeGoto(string label) {
        out << "@" << currentFunction << "$" << label << "\n0;JMP\n";
    }

    void writeIf(string label) {
        decSP();
        out << "D=M\n@" << currentFunction << "$" << label << "\nD;JNE\n";
    }

    void writeFunction(string functionName, int numLocals) {
        currentFunction = functionName;
        out << "(" << functionName << ")\n";
        for (int i = 0; i < numLocals; i++) {
            writePushPop("push", "constant", 0);
        }
    }

    void writeCall(string functionName, int numArgs) {
        string returnLabel = currentFunction + "$ret." + to_string(callCount++);
        
        // Push return address
        out << "@" << returnLabel << "\nD=A\n@SP\nA=M\nM=D\n"; incSP();
        // Push LCL, ARG, THIS, THAT
        for (string reg : {"LCL", "ARG", "THIS", "THAT"}) {
            out << "@" << reg << "\nD=M\n@SP\nA=M\nM=D\n"; incSP();
        }
        // ARG = SP - numArgs - 5
        out << "@SP\nD=M\n@5\nD=D-A\n@" << numArgs << "\nD=D-A\n@ARG\nM=D\n";
        // LCL = SP
        out << "@SP\nD=M\n@LCL\nM=D\n";
        // goto functionName
        out << "@" << functionName << "\n0;JMP\n";
        // (returnAddress)
        out << "(" << returnLabel << ")\n";
    }

    void writeReturn() {
        out << "// return\n";
        // FRAME = LCL (R14)
        out << "@LCL\nD=M\n@R14\nM=D\n";
        // RET = *(FRAME-5) (R15)
        out << "@5\nA=D-A\nD=M\n@R15\nM=D\n";
        // *ARG = pop()
        decSP();
        out << "D=M\n@ARG\nA=M\nM=D\n";
        // SP = ARG+1
        out << "@ARG\nD=M+1\n@SP\nM=D\n";
        // Restore THAT, THIS, ARG, LCL
        int offset = 1;
        for (string reg : {"THAT", "THIS", "ARG", "LCL"}) {
            out << "@R14\nD=M\n@" << offset++ << "\nA=D-A\nD=M\n@" << reg << "\nM=D\n";
        }
        // goto RET
        out << "@R15\nA=M\n0;JMP\n";
    }
};

int main(int argc, char* argv[]) {
    if (argc != 2) {
        cerr << "Usage: " << argv[0] << " <file.vm>\n";
        return 1;
    }

    string inputFile = argv[1];
    string baseName = inputFile.substr(0, inputFile.find_last_of('.'));
    string outputFile = baseName + ".asm";
    
    // Extract raw filename without path for static variables
    string rawName = baseName.substr(baseName.find_last_of("/\\") + 1);

    ifstream in(inputFile);
    if (!in.is_open()) {
        cerr << "Error opening input file.\n";
        return 1;
    }

    CodeWriter writer(outputFile);
    writer.setFileName(rawName);
    
    // Uncomment the following line if you are compiling a full program directory
    // and need the Bootstrap code (SP=256, call Sys.init). 
    // writer.writeInit();

    string line;
    while (getline(in, line)) {
        // Strip comments and whitespace
        size_t commentPos = line.find("//");
        if (commentPos != string::npos) line = line.substr(0, commentPos);
        
        line.erase(0, line.find_first_not_of(" \t\r\n"));
        line.erase(line.find_last_not_of(" \t\r\n") + 1);
        
        if (line.empty()) continue;

        // Parse command components
        stringstream ss(line);
        vector<string> tokens;
        string token;
        while (ss >> token) tokens.push_back(token);

        string cmd = tokens[0];

        if (cmd == "push" || cmd == "pop") {
            writer.writePushPop(cmd, tokens[1], stoi(tokens[2]));
        } else if (cmd == "label") {
            writer.writeLabel(tokens[1]);
        } else if (cmd == "goto") {
            writer.writeGoto(tokens[1]);
        } else if (cmd == "if-goto") {
            writer.writeIf(tokens[1]);
        } else if (cmd == "function") {
            writer.writeFunction(tokens[1], stoi(tokens[2]));
        } else if (cmd == "call") {
            writer.writeCall(tokens[1], stoi(tokens[2]));
        } else if (cmd == "return") {
            writer.writeReturn();
        } else {
            // Arithmetic / Logical commands (add, sub, neg, eq, etc.)
            writer.writeArithmetic(cmd);
        }
    }

    in.close();
    cout << "Translation successful: " << outputFile << "\n";
    return 0;
}