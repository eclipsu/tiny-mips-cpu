// Tests for the compiler's tokenizer (compiler/tokenizer.cpp).
#include "check.hpp"
#include "tokenizer.h"

#include <string>
#include <vector>

using T = TokenType;

struct Expected {
    TokenType type;
    std::string text = "";
};

// Only these carry text that matters; for the rest the type says everything.
static bool hasText(T type) {
    return type == T::IDENTIFIER || type == T::NUMBER || type == T::CHAR_LITERAL || type == T::STRING;
}

template <class Tok>
static std::string show(const std::vector<Tok>& tokens) {
    std::string out;
    for (const Tok& t : tokens) {
        out += tokenTypeName(t.type);
        if (hasText(t.type)) out += "(" + t.text + ")";
        out += " ";
    }
    return out;
}

// Tokenizes `input` and compares with `expected`. The final END is added for you.
static void lex(const std::string& name, const std::string& input, std::vector<Expected> expected,
                const std::string& hint = "") {
    expected.push_back({T::END});
    std::vector<Token> actual = tokenize(input);

    bool ok = actual.size() == expected.size();
    for (size_t i = 0; ok && i < actual.size(); i++) {
        if (actual[i].type != expected[i].type) ok = false;
        else if (hasText(actual[i].type) && actual[i].text != expected[i].text) ok = false;
    }
    if (ok) t::pass(name);
    else    t::fail(name + "   input: " + input, show(expected), show(actual), hint);
}

// Bad input: there must be an ERROR token somewhere, and END must still come last.
static void lexError(const std::string& name, const std::string& input, const std::string& hint = "") {
    std::vector<Token> actual = tokenize(input);
    bool found = false;
    for (const Token& tok : actual) found = found || tok.type == T::ERROR;
    if (found && actual.back().type == T::END) t::pass(name);
    else t::fail(name + "   input: " + input, "an ERROR token, then END last", show(actual), hint);
}

int main() {
    return t::run("Tokenizer", [] {
        t::section("1. Empty input and whitespace", [] {
            lex("empty string", "", {});
            lex("only spaces", "   ", {});
            lex("tabs and newlines", "\t\r\n ", {});
        });

        t::section("2. Punctuation", [] {
            lex("parentheses", "()", {{T::LPAREN}, {T::RPAREN}});
            lex("braces", "{}", {{T::LBRACE}, {T::RBRACE}});
            lex("brackets", "[]", {{T::LBRACKET}, {T::RBRACKET}});
            lex("comma, dot, semicolon", ",.;", {{T::COMMA}, {T::DOT}, {T::SEMICOLON}});
        });

        t::section("3. Arithmetic and bitwise operators", [] {
            lex("arithmetic", "+ - * / %", {{T::PLUS}, {T::MINUS}, {T::STAR}, {T::SLASH}, {T::PERCENT}});
            lex("bitwise", "& | ^ ~", {{T::AMPERSAND}, {T::PIPE}, {T::CARET}, {T::TILDE}});
            lex("shifts", "<< >>", {{T::SHIFT_LEFT}, {T::SHIFT_RIGHT}});
        });

        t::section("4. Assignment, comparison, logic", [] {
            lex("assign", "=", {{T::ASSIGN}});
            lex("equal", "==", {{T::EQUAL}});
            lex("not equal", "!=", {{T::NOT_EQUAL}});
            lex("less, greater", "< >", {{T::LESS}, {T::GREATER}});
            lex("less or equal, greater or equal", "<= >=", {{T::LESS_EQUAL}, {T::GREATER_EQUAL}});
            lex("logical and, or, not", "&& || !", {{T::AND_AND}, {T::OR_OR}, {T::NOT}});
        });

        t::section("5. Longest match wins", [] {
            lex("=== is == then =", "===", {{T::EQUAL}, {T::ASSIGN}});
            lex("<<= is << then =", "<<=", {{T::SHIFT_LEFT}, {T::ASSIGN}});
            lex("&&& is && then &", "&&&", {{T::AND_AND}, {T::AMPERSAND}});
            lex("a space splits < =", "< =", {{T::LESS}, {T::ASSIGN}});
            lex("a space splits & &", "& &", {{T::AMPERSAND}, {T::AMPERSAND}});
            lex("operator as the last character", "a<", {{T::IDENTIFIER, "a"}, {T::LESS}});
        });

        t::section("6. Numbers and minus", [] {
            lex("one digit", "7", {{T::NUMBER, "7"}});
            lex("many digits", "2026", {{T::NUMBER, "2026"}});
            lex("two numbers", "1 2", {{T::NUMBER, "1"}, {T::NUMBER, "2"}});
            const char* hint = "the tokenizer can't know if - is a sign or a subtraction; who can?";
            lex("a-1 is a subtraction", "a-1", {{T::IDENTIFIER, "a"}, {T::MINUS}, {T::NUMBER, "1"}}, hint);
            lex("-5 is MINUS then 5", "-5", {{T::MINUS}, {T::NUMBER, "5"}}, hint);
            lex("3 - -2", "3 - -2", {{T::NUMBER, "3"}, {T::MINUS}, {T::MINUS}, {T::NUMBER, "2"}}, hint);
        });

        t::section("7. Type names", [] {
            lex("int is a 32-bit int", "int", {{T::I32}});
            lex("signed", "int8 int16 int32 int64", {{T::I8}, {T::I16}, {T::I32}, {T::I64}});
            lex("unsigned", "uint8 uint16 uint32 uint64", {{T::U8}, {T::U16}, {T::U32}, {T::U64}});
            lex("bool void str", "bool void str", {{T::BOOL}, {T::VOID}, {T::STR}});
        });

        t::section("8. Keywords", [] {
            lex("if else", "if else", {{T::IF}, {T::ELSE}});
            lex("loops", "while for break continue", {{T::WHILE}, {T::FOR}, {T::BREAK}, {T::CONTINUE}});
            lex("return", "return", {{T::RETURN}});
            lex("true false", "true false", {{T::TRUE}, {T::FALSE}});
        });

        t::section("9. Identifiers", [] {
            lex("simple", "count", {{T::IDENTIFIER, "count"}});
            lex("underscores and digits", "_tmp my_var x2",
                {{T::IDENTIFIER, "_tmp"}, {T::IDENTIFIER, "my_var"}, {T::IDENTIFIER, "x2"}});
            lex("starts with a keyword", "iffy int8x",
                {{T::IDENTIFIER, "iffy"}, {T::IDENTIFIER, "int8x"}});
            lex("keywords are case-sensitive", "While INT",
                {{T::IDENTIFIER, "While"}, {T::IDENTIFIER, "INT"}});
        });

        t::section("10. Char literals", [] {
            lex("letter, no quotes in text", "'a'", {{T::CHAR_LITERAL, "a"}});
            lex("space", "' '", {{T::CHAR_LITERAL, " "}});
            lex("escaped newline becomes one character", R"('\n')", {{T::CHAR_LITERAL, "\n"}});
            lex("escaped single quote", R"('\'')", {{T::CHAR_LITERAL, "'"}});
            lexError("empty", "''");
            lexError("too long", "'ab'");
            lexError("missing closing quote", "'a");
        });

        t::section("11. Strings", [] {
            lex("simple, no quotes in text", R"("hello world")", {{T::STRING, "hello world"}});
            lex("empty", R"("")", {{T::STRING, ""}});
            lex("keyword inside", R"("while")", {{T::STRING, "while"}});
            lex("escapes are decoded", R"("a\tb\n")", {{T::STRING, "a\tb\n"}});
            lex("escaped quote doesn't end it", R"("a\"b")", {{T::STRING, "a\"b"}});
            lex("escaped backslash, then the end", R"("a\\")", {{T::STRING, "a\\"}});
            lexError("missing closing quote", R"("hello)");
            lexError("backslash is the last character", "\"a\\", "don't read past the end of input");
        });

        t::section("12. Comments", [] {
            lex("whole line", "// hello", {});
            lex("ends at the newline", "a // b\nc", {{T::IDENTIFIER, "a"}, {T::IDENTIFIER, "c"}});
            lex("one slash is division", "a/b", {{T::IDENTIFIER, "a"}, {T::SLASH}, {T::IDENTIFIER, "b"}});
            lex("// inside a string is text", R"("a//b")", {{T::STRING, "a//b"}});
        });

        t::section("13. Errors", [] {
            lex("unknown character", "@", {{T::ERROR}});
            lex("keeps going after an error", "a @ b",
                {{T::IDENTIFIER, "a"}, {T::ERROR}, {T::IDENTIFIER, "b"}});
        });

        t::section("14. Real code", [] {
            lex("declaration", "int x = 5;",
                {{T::I32}, {T::IDENTIFIER, "x"}, {T::ASSIGN}, {T::NUMBER, "5"}, {T::SEMICOLON}});
            lex("no spaces", "while(i<=n){",
                {{T::WHILE}, {T::LPAREN}, {T::IDENTIFIER, "i"}, {T::LESS_EQUAL}, {T::IDENTIFIER, "n"},
                 {T::RPAREN}, {T::LBRACE}});
            lex("array access", "a[i+1]=0;",
                {{T::IDENTIFIER, "a"}, {T::LBRACKET}, {T::IDENTIFIER, "i"}, {T::PLUS}, {T::NUMBER, "1"},
                 {T::RBRACKET}, {T::ASSIGN}, {T::NUMBER, "0"}, {T::SEMICOLON}});
            lex("recursive factorial",
                "int fact(int n) {\n"
                "    if (n < 2) return 1;  // base case\n"
                "    return n * fact(n-1);\n"
                "}\n",
                {{T::I32}, {T::IDENTIFIER, "fact"}, {T::LPAREN}, {T::I32}, {T::IDENTIFIER, "n"},
                 {T::RPAREN}, {T::LBRACE},
                 {T::IF}, {T::LPAREN}, {T::IDENTIFIER, "n"}, {T::LESS}, {T::NUMBER, "2"}, {T::RPAREN},
                 {T::RETURN}, {T::NUMBER, "1"}, {T::SEMICOLON},
                 {T::RETURN}, {T::IDENTIFIER, "n"}, {T::STAR}, {T::IDENTIFIER, "fact"}, {T::LPAREN},
                 {T::IDENTIFIER, "n"}, {T::MINUS}, {T::NUMBER, "1"}, {T::RPAREN}, {T::SEMICOLON},
                 {T::RBRACE}});
        });

        t::section("15. Every type has a name", [] {
            std::string missing;
            for (int i = 0; i <= static_cast<int>(T::ERROR); i++)
                if (tokenTypeName(static_cast<T>(i)) == "UNKNOWN") missing += std::to_string(i) + " ";
            t::check("tokenTypeName covers the enum (numbers missing)", missing, "",
                     "ERROR must stay last in TokenType for this check to see them all");
        });
    });
}
