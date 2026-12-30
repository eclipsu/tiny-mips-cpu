#include "tokenizer.h"
#include <cctype>
#include <unordered_map>
#include <vector>
#include <string>


static const std::unordered_map<std::string, TokenType> KEYWORDS = {
    // types
    {"int", TokenType::I32},     {"int8", TokenType::I8},
    {"int16", TokenType::I16},   {"int32", TokenType::I32},
    {"int64", TokenType::I64},   {"uint", TokenType::U32},
    {"uint8", TokenType::U8},    {"uint16", TokenType::U16},
    {"uint32", TokenType::U32},  {"uint64", TokenType::U64},
    {"bool", TokenType::BOOL},   {"void", TokenType::VOID},
    {"true", TokenType::TRUE}, {"false", TokenType::FALSE},
    {"str", TokenType::STR},

    // keywords
    {"if", TokenType::IF},       {"else", TokenType::ELSE},
    {"while", TokenType::WHILE}, {"for", TokenType::FOR},
    {"break", TokenType::BREAK}, {"continue", TokenType::CONTINUE},
    {"return", TokenType::RETURN},
};

static bool isDigit(char c)     { return std::isdigit(static_cast<unsigned char>(c)); }
static bool isLetter(char c)    { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
static bool isWordChar(char c)  { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

std::vector<Token> tokenize(const std::string& input) {
    std::vector<Token> tokens;

    for (size_t i = 0; i < input.size(); i++) {
        char c = input[i];

        char next = (i + 1 < input.size()) ? input[i + 1] : '\0';

        // skip whitespace
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') continue;

        if (c == '/' && next == '/') {
            while (i + 1 < input.size() && input[i + 1] != '\n') i++;
            continue;
        }

        // Single-character symbols
        if (c == '+') { tokens.push_back({TokenType::PLUS, "+"}); continue; }
        if (c == '-') { tokens.push_back({TokenType::MINUS, "-"}); continue; }
        if (c == '*') { tokens.push_back({TokenType::STAR, "*"}); continue; }
        if (c == '/') { tokens.push_back({TokenType::SLASH, "/"}); continue; }
        if (c == '%') { tokens.push_back({TokenType::PERCENT, "%"}); continue; }
        if (c == '^') { tokens.push_back({TokenType::CARET, "^"}); continue; }
        if (c == '~') { tokens.push_back({TokenType::TILDE, "~"}); continue; }
        if (c == '(') { tokens.push_back({TokenType::LPAREN, "("}); continue; }
        if (c == ')') { tokens.push_back({TokenType::RPAREN, ")"}); continue; }
        if (c == '{') { tokens.push_back({TokenType::LBRACE, "{"}); continue; }
        if (c == '}') { tokens.push_back({TokenType::RBRACE, "}"}); continue; }
        if (c == '[') { tokens.push_back({TokenType::LBRACKET, "["}); continue; }
        if (c == ']') { tokens.push_back({TokenType::RBRACKET, "]"}); continue; }
        if (c == ',') { tokens.push_back({TokenType::COMMA, ","}); continue; }
        if (c == '.') { tokens.push_back({TokenType::DOT, "."}); continue; }
        if (c == ';') { tokens.push_back({TokenType::SEMICOLON, ";"}); continue; }

        // Symbols that might be two characters
        if (c == '=') {
            if (next == '=') { tokens.push_back({TokenType::EQUAL, "=="}); i++; }
            else { tokens.push_back({TokenType::ASSIGN, "="}); }
            continue;
        }

        if (c == '!') {
            if (next == '=') { tokens.push_back({TokenType::NOT_EQUAL, "!="}); i++; }
            else { tokens.push_back({TokenType::NOT, "!"}); }
            continue;
        }

        if (c == '<') {
            if (next == '=') { tokens.push_back({TokenType::LESS_EQUAL, "<="}); i++; }
            else if (next == '<') { tokens.push_back({TokenType::SHIFT_LEFT, "<<"}); i++; }
            else { tokens.push_back({TokenType::LESS, "<"}); }
            continue;
        }

        if (c == '>') {
            if (next == '=') { tokens.push_back({TokenType::GREATER_EQUAL, ">="}); i++; }
            else if (next == '>') { tokens.push_back({TokenType::SHIFT_RIGHT, ">>"}); i++; }
            else { tokens.push_back({TokenType::GREATER, ">"}); }
            continue;
        }

        if (c == '&') {
            if (next == '&') { tokens.push_back({TokenType::AND_AND, "&&"}); i++; }
            else { tokens.push_back({TokenType::AMPERSAND, "&"}); }
            continue;
        }

        if (c == '|') {
            if (next == '|') { tokens.push_back({TokenType::OR_OR, "||"}); i++; }
            else { tokens.push_back({TokenType::PIPE, "|"}); }
            continue;
        }


        // Numbers: 7, 2026 (a minus sign is its own token)
        if (isDigit(c)) {
            std::string buffer(1, c);
            while (i + 1 < input.size() && isDigit(input[i + 1])) {
                i++;
                buffer += input[i];
            }
            tokens.push_back({TokenType::NUMBER, buffer});
            continue;
        }

        
        if (isLetter(c)) {
            std::string buffer(1, c);
            while (i + 1 < input.size() && isWordChar(input[i + 1])) {
                i++;
                buffer += input[i];
            }

            auto found = KEYWORDS.find(buffer);
            if (found != KEYWORDS.end()) tokens.push_back({found->second, buffer});
            else                         tokens.push_back({TokenType::IDENTIFIER, buffer});
            continue;
        }

        // "string" and 'c'
        if (c == '"' || c == '\'') {
            std::string buffer;
            size_t j = i + 1;
            while (j < input.size() && input[j] != c) {
                if (input[j] == '\\' && j + 1 < input.size()) {
                    char e = input[++j];          // skip the backslash
                    buffer += e == 'n' ? '\n' : e == 't' ? '\t' : e == '0' ? '\0' : e;
                } else {
                    buffer += input[j];
                }
                j++;
            }
            if (j >= input.size()) {
                tokens.push_back({TokenType::ERROR, input.substr(i)});
                break;
            }
            TokenType type = c == '"'           ? TokenType::STRING
                        : buffer.size() == 1 ? TokenType::CHAR_LITERAL
                                                : TokenType::ERROR;
            tokens.push_back({type, buffer});
            i = j;
            continue;
        }

        tokens.push_back({TokenType::ERROR, std::string(1, c)});
    }

    tokens.push_back({TokenType::END, ""});
    return tokens;
}

std::string tokenTypeName(TokenType type) {
    switch (type) {
        case TokenType::I8: return "I8";
        case TokenType::I16: return "I16";
        case TokenType::I32: return "I32";
        case TokenType::I64: return "I64";
        case TokenType::U8: return "U8";
        case TokenType::U16: return "U16";
        case TokenType::U32: return "U32";
        case TokenType::U64: return "U64";
        case TokenType::BOOL: return "BOOL";
        case TokenType::VOID: return "VOID";
        case TokenType::STR: return "STR";
        case TokenType::IF: return "IF";
        case TokenType::ELSE: return "ELSE";
        case TokenType::WHILE: return "WHILE";
        case TokenType::FOR: return "FOR";
        case TokenType::BREAK: return "BREAK";
        case TokenType::CONTINUE: return "CONTINUE";
        case TokenType::RETURN: return "RETURN";
        case TokenType::IDENTIFIER: return "IDENTIFIER";
        case TokenType::NUMBER: return "NUMBER";
        case TokenType::CHAR_LITERAL: return "CHAR_LITERAL";
        case TokenType::STRING: return "STRING";
        case TokenType::PLUS: return "PLUS";
        case TokenType::MINUS: return "MINUS";
        case TokenType::STAR: return "STAR";
        case TokenType::SLASH: return "SLASH";
        case TokenType::PERCENT: return "PERCENT";
        case TokenType::ASSIGN: return "ASSIGN";
        case TokenType::EQUAL: return "EQUAL";
        case TokenType::NOT_EQUAL: return "NOT_EQUAL";
        case TokenType::LESS: return "LESS";
        case TokenType::GREATER: return "GREATER";
        case TokenType::LESS_EQUAL: return "LESS_EQUAL";
        case TokenType::GREATER_EQUAL: return "GREATER_EQUAL";
        case TokenType::AND_AND: return "AND_AND";
        case TokenType::OR_OR: return "OR_OR";
        case TokenType::NOT: return "NOT";
        case TokenType::AMPERSAND: return "AMPERSAND";
        case TokenType::PIPE: return "PIPE";
        case TokenType::CARET: return "CARET";
        case TokenType::TILDE: return "TILDE";
        case TokenType::SHIFT_LEFT: return "SHIFT_LEFT";
        case TokenType::SHIFT_RIGHT: return "SHIFT_RIGHT";
        case TokenType::LPAREN: return "LPAREN";
        case TokenType::RPAREN: return "RPAREN";
        case TokenType::LBRACE: return "LBRACE";
        case TokenType::RBRACE: return "RBRACE";
        case TokenType::LBRACKET: return "LBRACKET";
        case TokenType::RBRACKET: return "RBRACKET";
        case TokenType::COMMA: return "COMMA";
        case TokenType::DOT: return "DOT";
        case TokenType::SEMICOLON: return "SEMICOLON";
        case TokenType::END: return "END";
        case TokenType::ERROR: return "ERROR";
        case TokenType::TRUE: return "TRUE";
        case TokenType::FALSE: return "FALSE";
    }
    return "UNKNOWN";
}