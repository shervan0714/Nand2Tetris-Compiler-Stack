#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <unordered_map>
#include <filesystem>
#include <cctype>

using namespace std;
namespace fs = std::filesystem;

// --- Enums & Structs ---
enum TokenType { KEYWORD, SYMBOL, IDENTIFIER, INT_CONST, STRING_CONST, NONE_TOKEN };
enum Keyword { CLASS, METHOD, FUNCTION, CONSTRUCTOR, INT, BOOLEAN, CHAR, VOID, VAR, STATIC, FIELD, LET, DO, IF, ELSE, WHILE, RETURN, TRUE, FALSE, J_NULL, THIS, NONE_KEYWORD };
enum Kind { K_STATIC, K_FIELD, K_ARG, K_VAR, K_NONE };
enum Segment { S_CONST, S_ARG, S_LOCAL, S_STATIC, S_THIS, S_THAT, S_POINTER, S_TEMP };
enum Command { C_ADD, C_SUB, C_NEG, C_EQ, C_GT, C_LT, C_AND, C_OR, C_NOT };

struct Symbol {
    string type;
    Kind kind;
    int index;
};

// --- Symbol Table ---
class SymbolTable {
private:
    unordered_map<string, Symbol> classScope;
    unordered_map<string, Symbol> subScope;
    int counts[4] = {0, 0, 0, 0}; // STATIC, FIELD, ARG, VAR

public:
    void startSubroutine() {
        subScope.clear();
        counts[K_ARG] = 0;
        counts[K_VAR] = 0;
    }

    void define(string name, string type, Kind kind) {
        Symbol sym = {type, kind, counts[kind]++};
        if (kind == K_STATIC || kind == K_FIELD) classScope[name] = sym;
        else subScope[name] = sym;
    }

    int varCount(Kind kind) { return counts[kind]; }

    Kind kindOf(string name) {
        if (subScope.count(name)) return subScope[name].kind;
        if (classScope.count(name)) return classScope[name].kind;
        return K_NONE;
    }

    string typeOf(string name) {
        if (subScope.count(name)) return subScope[name].type;
        if (classScope.count(name)) return classScope[name].type;
        return "";
    }

    int indexOf(string name) {
        if (subScope.count(name)) return subScope[name].index;
        if (classScope.count(name)) return classScope[name].index;
        return -1;
    }
};

// --- VM Writer ---
class VMWriter {
private:
    ofstream out;
    string segToStr(Segment seg) {
        switch(seg) {
            case S_CONST: return "constant"; case S_ARG: return "argument";
            case S_LOCAL: return "local"; case S_STATIC: return "static";
            case S_THIS: return "this"; case S_THAT: return "that";
            case S_POINTER: return "pointer"; case S_TEMP: return "temp";
        }
        return "";
    }
public:
    VMWriter(string filename) { out.open(filename); }
    ~VMWriter() { out.close(); }
    void writePush(Segment seg, int index) { out << "push " << segToStr(seg) << " " << index << "\n"; }
    void writePop(Segment seg, int index) { out << "pop " << segToStr(seg) << " " << index << "\n"; }
    void writeArithmetic(Command cmd) {
        string cmds[] = {"add", "sub", "neg", "eq", "gt", "lt", "and", "or", "not"};
        out << cmds[cmd] << "\n";
    }
    void writeLabel(string label) { out << "label " << label << "\n"; }
    void writeGoto(string label) { out << "goto " << label << "\n"; }
    void writeIf(string label) { out << "if-goto " << label << "\n"; }
    void writeCall(string name, int nArgs) { out << "call " << name << " " << nArgs << "\n"; }
    void writeFunction(string name, int nLocals) { out << "function " << name << " " << nLocals << "\n"; }
    void writeReturn() { out << "return\n"; }
};

// --- Jack Tokenizer ---
class JackTokenizer {
private:
    ifstream in;
    string currentToken;
    TokenType currType;
    unordered_map<string, Keyword> kwMap;

    void skipWhitespaceAndComments() {
        char c;
        while (in.get(c)) {
            if (isspace(c)) continue;
            if (c == '/') {
                char next = in.peek();
                if (next == '/') {
                    string line; getline(in, line); // line comment
                } else if (next == '*') {
                    in.get(); // consume '*'
                    bool inComment = true;
                    while (inComment && in.get(c)) {
                        if (c == '*' && in.peek() == '/') {
                            in.get(); inComment = false;
                        }
                    }
                } else {
                    in.unget(); break;
                }
            } else {
                in.unget(); break;
            }
        }
    }

public:
    JackTokenizer(string filename) {
        in.open(filename);
        kwMap = {{"class", CLASS}, {"method", METHOD}, {"function", FUNCTION}, {"constructor", CONSTRUCTOR},
                 {"int", INT}, {"boolean", BOOLEAN}, {"char", CHAR}, {"void", VOID}, {"var", VAR},
                 {"static", STATIC}, {"field", FIELD}, {"let", LET}, {"do", DO}, {"if", IF},
                 {"else", ELSE}, {"while", WHILE}, {"return", RETURN}, {"true", TRUE}, {"false", FALSE},
                 {"null", J_NULL}, {"this", THIS}};
    }
    ~JackTokenizer() { in.close(); }

    bool hasMoreTokens() {
        skipWhitespaceAndComments();
        return in.peek() != EOF;
    }

    void advance() {
        skipWhitespaceAndComments();
        char c = in.get();
        currentToken = "";
        
        if (string("{}()[].,;+-*/&|<>=~").find(c) != string::npos) {
            currentToken += c; currType = SYMBOL;
        } else if (isdigit(c)) {
            currentToken += c;
            while (isdigit(in.peek())) currentToken += (char)in.get();
            currType = INT_CONST;
        } else if (c == '"') {
            while ((c = in.get()) != '"') currentToken += c;
            currType = STRING_CONST;
        } else if (isalpha(c) || c == '_') {
            currentToken += c;
            while (isalnum(in.peek()) || in.peek() == '_') currentToken += (char)in.get();
            currType = (kwMap.count(currentToken)) ? KEYWORD : IDENTIFIER;
        }
    }

    TokenType tokenType() { return currType; }
    Keyword keyWord() { return kwMap[currentToken]; }
    char symbol() { return currentToken[0]; }
    string identifier() { return currentToken; }
    int intVal() { return stoi(currentToken); }
    string stringVal() { return currentToken; }
};

// --- Compilation Engine ---
class CompilationEngine {
private:
    JackTokenizer* tk;
    VMWriter* vm;
    SymbolTable st;
    string className;
    int labelCount = 0;

    void next() { if (tk->hasMoreTokens()) tk->advance(); }
    
    string newLabel() { return "L" + to_string(labelCount++); }

    Segment kindToSeg(Kind k) {
        if (k == K_STATIC) return S_STATIC;
        if (k == K_FIELD) return S_THIS;
        if (k == K_ARG) return S_ARG;
        return S_LOCAL;
    }

public:
    CompilationEngine(string inFile, string outFile) {
        tk = new JackTokenizer(inFile);
        vm = new VMWriter(outFile);
        next();
        CompileClass();
    }
    ~CompilationEngine() { delete tk; delete vm; }

    void CompileClass() {
        next(); // 'class'
        className = tk->identifier(); next(); // className
        next(); // '{'
        while (tk->tokenType() == KEYWORD && (tk->keyWord() == STATIC || tk->keyWord() == FIELD)) {
            CompileClassVarDec();
        }
        while (tk->tokenType() == KEYWORD && (tk->keyWord() == CONSTRUCTOR || tk->keyWord() == FUNCTION || tk->keyWord() == METHOD)) {
            CompileSubroutine();
        }
        next(); // '}'
    }

    void CompileClassVarDec() {
        Kind kind = (tk->keyWord() == STATIC) ? K_STATIC : K_FIELD; next();
        string type = (tk->tokenType() == KEYWORD) ? tk->identifier() : tk->identifier(); next();
        st.define(tk->identifier(), type, kind); next();
        while (tk->tokenType() == SYMBOL && tk->symbol() == ',') {
            next(); // ','
            st.define(tk->identifier(), type, kind); next();
        }
        next(); // ';'
    }

    void CompileSubroutine() {
        st.startSubroutine();
        Keyword subType = tk->keyWord(); next(); // constructor/function/method
        next(); // void/type
        string subName = tk->identifier(); next(); // name
        
        if (subType == METHOD) st.define("this", className, K_ARG);
        
        next(); // '('
        CompileParameterList();
        next(); // ')'
        
        // Subroutine Body
        next(); // '{'
        while (tk->tokenType() == KEYWORD && tk->keyWord() == VAR) CompileVarDec();
        
        vm->writeFunction(className + "." + subName, st.varCount(K_VAR));
        
        if (subType == CONSTRUCTOR) {
            vm->writePush(S_CONST, st.varCount(K_FIELD));
            vm->writeCall("Memory.alloc", 1);
            vm->writePop(S_POINTER, 0); // anchor this
        } else if (subType == METHOD) {
            vm->writePush(S_ARG, 0);
            vm->writePop(S_POINTER, 0);
        }
        
        CompileStatements();
        next(); // '}'
    }

    void CompileParameterList() {
        if (tk->tokenType() != SYMBOL || tk->symbol() != ')') {
            string type = tk->identifier(); next();
            st.define(tk->identifier(), type, K_ARG); next();
            while (tk->tokenType() == SYMBOL && tk->symbol() == ',') {
                next(); // ','
                type = tk->identifier(); next();
                st.define(tk->identifier(), type, K_ARG); next();
            }
        }
    }

    void CompileVarDec() {
        next(); // 'var'
        string type = tk->identifier(); next();
        st.define(tk->identifier(), type, K_VAR); next();
        while (tk->tokenType() == SYMBOL && tk->symbol() == ',') {
            next(); // ','
            st.define(tk->identifier(), type, K_VAR); next();
        }
        next(); // ';'
    }

    void CompileStatements() {
        while (tk->tokenType() == KEYWORD) {
            switch(tk->keyWord()) {
                case LET: CompileLet(); break;
                case IF: CompileIf(); break;
                case WHILE: CompileWhile(); break;
                case DO: CompileDo(); break;
                case RETURN: CompileReturn(); break;
                default: return;
            }
        }
    }

    void CompileDo() {
        next(); // 'do'
        CompileExpression(); // Subroutine call is parsed as an expression term
        vm->writePop(S_TEMP, 0); // discard return value
        next(); // ';'
    }

    void CompileLet() {
        next(); // 'let'
        string varName = tk->identifier(); next();
        bool isArray = false;
        if (tk->tokenType() == SYMBOL && tk->symbol() == '[') {
            isArray = true;
            next(); // '['
            CompileExpression();
            next(); // ']'
            vm->writePush(kindToSeg(st.kindOf(varName)), st.indexOf(varName));
            vm->writeArithmetic(C_ADD);
        }
        next(); // '='
        CompileExpression();
        next(); // ';'
        
        if (isArray) {
            vm->writePop(S_TEMP, 0);
            vm->writePop(S_POINTER, 1);
            vm->writePush(S_TEMP, 0);
            vm->writePop(S_THAT, 0);
        } else {
            vm->writePop(kindToSeg(st.kindOf(varName)), st.indexOf(varName));
        }
    }

    void CompileWhile() {
        string L1 = newLabel(), L2 = newLabel();
        next(); // 'while'
        vm->writeLabel(L1);
        next(); // '('
        CompileExpression();
        next(); // ')'
        vm->writeArithmetic(C_NOT);
        vm->writeIf(L2);
        next(); // '{'
        CompileStatements();
        next(); // '}'
        vm->writeGoto(L1);
        vm->writeLabel(L2);
    }

    void CompileReturn() {
        next(); // 'return'
        if (tk->tokenType() != SYMBOL || tk->symbol() != ';') {
            CompileExpression();
        } else {
            vm->writePush(S_CONST, 0);
        }
        vm->writeReturn();
        next(); // ';'
    }

    void CompileIf() {
        string L1 = newLabel(), L2 = newLabel();
        next(); // 'if'
        next(); // '('
        CompileExpression();
        next(); // ')'
        vm->writeArithmetic(C_NOT);
        vm->writeIf(L1);
        next(); // '{'
        CompileStatements();
        next(); // '}'
        vm->writeGoto(L2);
        vm->writeLabel(L1);
        if (tk->tokenType() == KEYWORD && tk->keyWord() == ELSE) {
            next(); // 'else'
            next(); // '{'
            CompileStatements();
            next(); // '}'
        }
        vm->writeLabel(L2);
    }

    void CompileExpression() {
        CompileTerm();
        while (tk->tokenType() == SYMBOL && string("+-*/&|<>=").find(tk->symbol()) != string::npos) {
            char op = tk->symbol(); next();
            CompileTerm();
            if (op == '+') vm->writeArithmetic(C_ADD);
            else if (op == '-') vm->writeArithmetic(C_SUB);
            else if (op == '*') vm->writeCall("Math.multiply", 2);
            else if (op == '/') vm->writeCall("Math.divide", 2);
            else if (op == '&') vm->writeArithmetic(C_AND);
            else if (op == '|') vm->writeArithmetic(C_OR);
            else if (op == '<') vm->writeArithmetic(C_LT);
            else if (op == '>') vm->writeArithmetic(C_GT);
            else if (op == '=') vm->writeArithmetic(C_EQ);
        }
    }

    void CompileTerm() {
        if (tk->tokenType() == INT_CONST) {
            vm->writePush(S_CONST, tk->intVal()); next();
        } else if (tk->tokenType() == STRING_CONST) {
            string str = tk->stringVal(); next();
            vm->writePush(S_CONST, str.length());
            vm->writeCall("String.new", 1);
            for (char c : str) {
                vm->writePush(S_CONST, c);
                vm->writeCall("String.appendChar", 2);
            }
        } else if (tk->tokenType() == KEYWORD) {
            if (tk->keyWord() == TRUE) { vm->writePush(S_CONST, 1); vm->writeArithmetic(C_NEG); }
            else if (tk->keyWord() == FALSE || tk->keyWord() == J_NULL) vm->writePush(S_CONST, 0);
            else if (tk->keyWord() == THIS) vm->writePush(S_POINTER, 0);
            next();
        } else if (tk->tokenType() == SYMBOL && tk->symbol() == '(') {
            next(); // '('
            CompileExpression();
            next(); // ')'
        } else if (tk->tokenType() == SYMBOL && (tk->symbol() == '-' || tk->symbol() == '~')) {
            char op = tk->symbol(); next();
            CompileTerm();
            vm->writeArithmetic((op == '-') ? C_NEG : C_NOT);
        } else {
            string name = tk->identifier(); next();
            if (tk->tokenType() == SYMBOL && tk->symbol() == '[') { // Array
                next(); // '['
                CompileExpression();
                next(); // ']'
                vm->writePush(kindToSeg(st.kindOf(name)), st.indexOf(name));
                vm->writeArithmetic(C_ADD);
                vm->writePop(S_POINTER, 1);
                vm->writePush(S_THAT, 0);
            } else if (tk->tokenType() == SYMBOL && (tk->symbol() == '(' || tk->symbol() == '.')) { // Subroutine call
                string funcName = name;
                int nArgs = 0;
                if (tk->symbol() == '.') {
                    next(); // '.'
                    string subName = tk->identifier(); next();
                    if (st.kindOf(name) != K_NONE) { // Method call on object
                        vm->writePush(kindToSeg(st.kindOf(name)), st.indexOf(name));
                        funcName = st.typeOf(name) + "." + subName;
                        nArgs = 1;
                    } else { // Function call on Class
                        funcName = name + "." + subName;
                    }
                } else { // Method call on 'this'
                    vm->writePush(S_POINTER, 0);
                    funcName = className + "." + name;
                    nArgs = 1;
                }
                next(); // '('
                nArgs += CompileExpressionList();
                next(); // ')'
                vm->writeCall(funcName, nArgs);
            } else { // Variable
                vm->writePush(kindToSeg(st.kindOf(name)), st.indexOf(name));
            }
        }
    }

    int CompileExpressionList() {
        int nArgs = 0;
        if (tk->tokenType() != SYMBOL || tk->symbol() != ')') {
            CompileExpression(); nArgs++;
            while (tk->tokenType() == SYMBOL && tk->symbol() == ',') {
                next(); // ','
                CompileExpression(); nArgs++;
            }
        }
        return nArgs;
    }
};

// --- Main Runner ---
int main(int argc, char* argv[]) {
    if (argc != 2) {
        cerr << "Usage: " << argv[0] << " <file.jack|directory>\n";
        return 1;
    }

    string path = argv[1];
    vector<string> files;

    if (fs::is_directory(path)) {
        for (const auto& entry : fs::directory_iterator(path)) {
            if (entry.path().extension() == ".jack") {
                files.push_back(entry.path().string());
            }
        }
    } else if (path.substr(path.find_last_of('.') + 1) == "jack") {
        files.push_back(path);
    } else {
        cerr << "Input must be a .jack file or a directory containing .jack files.\n";
        return 1;
    }

    for (const string& file : files) {
        string outFile = file.substr(0, file.find_last_of('.')) + ".vm";
        cout << "Compiling " << file << " -> " << outFile << "\n";
        CompilationEngine engine(file, outFile);
    }

    cout << "Compilation complete.\n";
    return 0;
}