#pragma once


#define LEXEMA_FIXSIZE 1
#define LT_MAXSIZE     65536
#define LT_TI_NULLIDX  (-1)

#define LEX_UINT       't'
#define LEX_CHAR       'c'
#define LEX_FUNCTION   'f'
#define LEX_PROCEDURE  'p'
#define LEX_RETURN     'r'
#define LEX_IF         'g'
#define LEX_ELSE       'e'
#define LEX_INPUT      'n'
#define LEX_OUTPUT     'o'

#define LEX_ID         'i'
#define LEX_LITERAL    'l'

#define LEX_SEMICOLON  ';'
#define LEX_COMMA      ','
#define LEX_LEFTBRACE  '{'
#define LEX_RIGHTBRACE '}'
#define LEX_LEFTHESIS  '('
#define LEX_RIGHTHESIS ')'
#define LEX_COLON      ':'
#define LEX_QUESTION   '?'
#define LEX_ASSIGN     '='
#define LEX_PLUSPLUS   'U'
#define LEX_MINUSMINUS 'D'
#define LEX_TILDE      '~'

#define LEX_POLIZ_PLACEHOLDER '#'

namespace LT {
    struct Entry {
        char lexema[LEXEMA_FIXSIZE];
        int sn;
        int idxTI;
        int col;
        int sourceOffset;
    };

    struct LexTable {
        int maxsize;
        int size;
        Entry* table;
    };

    LexTable Create(int size);
    void Add(LexTable& lextable, Entry entry);
    Entry GetEntry(LexTable& lextable, int n);
    void Delete(LexTable& lextable);
}
