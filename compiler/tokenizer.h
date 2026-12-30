#pragma once
#include <string>
#include <vector>

enum class TokenType {
    // types
    I8, I16, I32, I64, 
    U8, U16, U32, U64, 
    BOOL, VOID, STR,

    // keywords
    IF, ELSE, WHILE, FOR, BREAK, CONTINUE, RETURN, TRUE, FALSE,

    // values
    IDENTIFIER, NUMBER, CHAR_LITERAL, STRING,

    // math stuff
    PLUS, MINUS, STAR, SLASH, PERCENT, EQUAL, NOT_EQUAL, LESS_EQUAL, GREATER_EQUAL, AND_AND, OR_OR, GREATER, LESS, ASSIGN, 

    // bit level
    AMPERSAND, PIPE, CARET, TILDE, SHIFT_LEFT, SHIFT_RIGHT, NOT, 

    // punctuation
    LPAREN, RPAREN, LBRACE, RBRACE, LBRACKET, RBRACKET,
    COMMA, DOT, SEMICOLON,

    // special
    END, ERROR

};

struct Token {
    TokenType type;
    std::string text;
};

std::vector<Token> tokenize(const std::string& input);

std::string tokenTypeName(TokenType type);
