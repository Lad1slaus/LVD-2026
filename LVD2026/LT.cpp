#include "LT.h"
#include "Error.h"

namespace LT {
    LexTable Create(int size) {
        if (size <= 0 || size > LT_MAXSIZE) {
            throw Error::geterror(125);
        }

        LexTable table = {};
        table.maxsize = size;
        table.table = new Entry[size]();
        return table;
    }

    void Add(LexTable& lextable, Entry entry) {
        if (lextable.table == nullptr || lextable.size < 0 || lextable.size >= lextable.maxsize) {
            throw Error::geterror(125);
        }
        lextable.table[lextable.size++] = entry;
    }

    Entry GetEntry(LexTable& lextable, int n) {
        if (lextable.table == nullptr || n < 0 || n >= lextable.size) {
            throw Error::geterror(0);
        }
        return lextable.table[n];
    }

    void Delete(LexTable& lextable) {
        delete[] lextable.table;
        lextable.table = nullptr;
        lextable.size = 0;
        lextable.maxsize = 0;
    }
}
