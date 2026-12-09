#pragma once


#define ID_MAXSIZE 65
#define TI_MAXSIZE 65536
#define TI_NULLIDX (-1)
#define TI_UINT_DEFAULT 0u
#define TI_CHAR_DEFAULT '\0'

namespace IT {
    enum IDDATATYPE { NONE = 0, UINT = 1, CHAR = 2 };

    enum IDTYPE
    {
        V = 1,
        F = 2,
        P = 3,
        L = 4,
        PA = 5
    };

    struct Entry {
        int idxfirstLE;
        char id[ID_MAXSIZE];
        IDDATATYPE iddatatype;
        IDTYPE idtype;
        union
        {
            unsigned int vint;
            unsigned char vchar;
        } value;
        int scope;
        int idxDefinition;
        int idxfirstParam;
        int nparams;
        bool used;
    };

    struct IdTable {
        int maxsize;
        int size;
        Entry* table;
    };

    IdTable Create(int size);
    void Add(IdTable& idtable, Entry entry);
    Entry GetEntry(IdTable& idtable, int n);
    int IsId(IdTable& idtable, const char* id);
    void Delete(IdTable& idtable);
}
