/*
 * File: Basic.cpp
 * ---------------
 * This file is the starter project for the BASIC interpreter.
 */

#include <cctype>
#include <iostream>
#include <string>
#include "exp.hpp"
#include "parser.hpp"
#include "program.hpp"
#include "Utils/error.hpp"
#include "Utils/tokenScanner.hpp"
#include "Utils/strlib.hpp"


/* Function prototypes */

void processLine(std::string line, Program &program, EvalState &state);
static void runProgram(Program &program, EvalState &state);
static void runProgramFrom(Program &program, EvalState &state, int startLine);
static bool parseIntStrict(const std::string &s, int &out);
static std::string trimCopy(const std::string &s);
static bool g_quit = false;

/* Main program */

int main() {
    EvalState state;
    Program program;
    while (true) {
        try {
            std::string input;
            if (!std::getline(std::cin, input)) break;
            if (g_quit) break;
            if (input.empty()) continue;
            processLine(input, program, state);
        } catch (ErrorException &ex) {
            std::cout << ex.getMessage() << std::endl;
        }
    }
    return 0;
}

static std::string trimCopy(const std::string &s) {
    return trim(s);
}

static bool parseIntStrict(const std::string &s, int &out) {
    if (s.empty()) return false;
    size_t i = 0;
    if (s[0] == '+' || s[0] == '-') i = 1;
    if (i == s.size()) return false;
    for (; i < s.size(); ++i) if (!isdigit(static_cast<unsigned char>(s[i]))) return false;
    try {
        out = std::stoi(s);
        return true;
    } catch (...) { return false; }
}

static void executeStatement(const std::string &stmt, Program &program, EvalState &state, int &pc, bool inRun, bool &jumped, bool &ended) {
    jumped = false; ended = false;
    TokenScanner scanner;
    scanner.ignoreWhitespace();
    scanner.scanNumbers();
    scanner.setInput(stmt);
    if (!scanner.hasMoreTokens()) return;
    std::string cmd = scanner.nextToken();
    std::string ucmd = toUpperCase(cmd);

    if (ucmd == "REM") {
        return;
    } else if (ucmd == "LET") {
        std::string rest = stmt.substr(stmt.find(cmd) + cmd.size());
        TokenScanner s2; s2.ignoreWhitespace(); s2.scanNumbers(); s2.setInput(rest);
        Expression *exp = parseExp(s2);
        try {
            (void) exp->eval(state);
        } catch (...) {
            delete exp;
            throw;
        }
        delete exp;
        return;
    } else if (ucmd == "PRINT") {
        std::string rest = stmt.substr(stmt.find(cmd) + cmd.size());
        TokenScanner s2; s2.ignoreWhitespace(); s2.scanNumbers(); s2.setInput(rest);
        Expression *exp = parseExp(s2);
        int val;
        try {
            val = exp->eval(state);
        } catch (...) {
            delete exp;
            throw;
        }
        delete exp;
        std::cout << val << std::endl;
        return;
    } else if (ucmd == "INPUT") {
        if (!scanner.hasMoreTokens()) error("SYNTAX ERROR");
        std::string var = scanner.nextToken();
        while (true) {
            std::cout << " ? ";
            std::cout.flush();
            std::string in;
            if (!std::getline(std::cin, in)) { error("INVALID NUMBER"); }
            in = trimCopy(in);
            int val;
            if (parseIntStrict(in, val)) {
                state.setValue(var, val);
                break;
            } else {
                std::cout << "INVALID NUMBER" << std::endl;
            }
        }
        return;
    } else if (ucmd == "END") {
        if (inRun) { ended = true; return; }
        return;
    } else if (ucmd == "GOTO") {
        if (!inRun) error("SYNTAX ERROR");
        if (!scanner.hasMoreTokens()) error("SYNTAX ERROR");
        std::string numtok = scanner.nextToken();
        int target = stringToInteger(numtok);
        if (program.getSourceLine(target).empty()) error("LINE NUMBER ERROR");
        pc = target;
        jumped = true;
        return;
    } else if (ucmd == "IF") {
        if (!inRun) error("SYNTAX ERROR");
        size_t thenPos = toUpperCase(stmt).find(" THEN ");
        if (thenPos == std::string::npos) error("SYNTAX ERROR");
        std::string cond = trimCopy(stmt.substr(2, thenPos - 2)); // after IF
        std::string after = trimCopy(stmt.substr(thenPos + 6));
        // split cond into lhs op rhs, try two-char ops first
        std::string op;
        size_t pos = std::string::npos;
        const char* ops2[] = {"<=", ">=", "<>"};
        for (auto o : ops2) {
            size_t p = cond.find(o);
            if (p != std::string::npos) { op = o; pos = p; break; }
        }
        if (pos == std::string::npos) {
            const char* ops1[] = {"=", "<", ">"};
            for (auto o : ops1) {
                size_t p = cond.find(o);
                if (p != std::string::npos) { op = o; pos = p; break; }
            }
        }
        if (pos == std::string::npos) error("SYNTAX ERROR");
        std::string left = trimCopy(cond.substr(0, pos));
        std::string right = trimCopy(cond.substr(pos + op.size()));
        TokenScanner sl; sl.ignoreWhitespace(); sl.scanNumbers(); sl.setInput(left);
        TokenScanner sr; sr.ignoreWhitespace(); sr.scanNumbers(); sr.setInput(right);
        Expression *el = parseExp(sl);
        Expression *er = parseExp(sr);
        int lv = el->eval(state); int rv = er->eval(state);
        delete el; delete er;
        bool condTrue = false;
        if (op == "=") condTrue = (lv == rv);
        else if (op == "<") condTrue = (lv < rv);
        else if (op == ">") condTrue = (lv > rv);
        else if (op == "<=") condTrue = (lv <= rv);
        else if (op == ">=") condTrue = (lv >= rv);
        else if (op == "<>") condTrue = (lv != rv);
        else error("SYNTAX ERROR");
        int target = stringToInteger(after);
        if (condTrue) {
            if (program.getSourceLine(target).empty()) error("LINE NUMBER ERROR");
            pc = target;
            jumped = true;
        }
        return;
    } else if (ucmd == "RUN") {
        runProgram(program, state);
        return;
    } else if (ucmd == "LIST") {
        int ln = program.getFirstLineNumber();
        while (ln != -1) {
            std::cout << program.getSourceLine(ln) << std::endl;
            ln = program.getNextLineNumber(ln);
        }
        return;
    } else if (ucmd == "CLEAR") {
        program.clear();
        state.Clear();
        return;
    } else if (ucmd == "QUIT") {
        g_quit = true;
        return;
    } else {
        error("SYNTAX ERROR");
    }
}

static void runProgram(Program &program, EvalState &state) {
    int pc = program.getFirstLineNumber();
    while (pc != -1) {
        std::string src = program.getSourceLine(pc);
        // find the statement part after the first space
        size_t sp = src.find(' ');
        std::string stmt = (sp == std::string::npos) ? "" : trimCopy(src.substr(sp + 1));
        bool jumped = false, ended = false;
        int cur = pc;
        executeStatement(stmt, program, state, pc, true, jumped, ended);
        if (ended) break;
        if (!jumped) pc = program.getNextLineNumber(cur);
    }
}

static void runProgramFrom(Program &program, EvalState &state, int startLine) {
    int pc = startLine;
    while (pc != -1) {
        std::string src = program.getSourceLine(pc);
        size_t sp = src.find(' ');
        std::string stmt = (sp == std::string::npos) ? "" : trimCopy(src.substr(sp + 1));
        bool jumped = false, ended = false;
        int cur = pc;
        executeStatement(stmt, program, state, pc, true, jumped, ended);
        if (ended) break;
        if (!jumped) pc = program.getNextLineNumber(cur);
    }
}

/*
 * Function: processLine
 */
void processLine(std::string line, Program &program, EvalState &state) {
    TokenScanner scanner;
    scanner.ignoreWhitespace();
    scanner.scanNumbers();
    scanner.setInput(line);
    if (!scanner.hasMoreTokens()) return;
    std::string first = scanner.nextToken();
    if (scanner.getTokenType(first) == NUMBER) {
        // program line
        if (!scanner.hasMoreTokens()) {
            program.removeSourceLine(stringToInteger(first));
            return;
        } else {
            // store the entire original line to preserve formatting
            program.addSourceLine(stringToInteger(first), line);
            return;
        }
    } else {
        int dummyPc = -1; bool jumped=false, ended=false;
        executeStatement(line, program, state, dummyPc, false, jumped, ended);
    }
}

