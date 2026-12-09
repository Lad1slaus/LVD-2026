#include "IT.h"
#include "Error.h"

#include <cstring>

namespace IT {
    IdTable Create(int size) {
        if (size <= 0 || size > TI_MAXSIZE) {
            throw Error::geterror(125);
        }

        IdTable table = {};
        table.maxsize = size;
        table.table = new Entry[size]();
        return table;
    }

    void Add(IdTable& idtable, Entry entry) {
        if (idtable.table == nullptr || idtable.size < 0 || idtable.size >= idtable.maxsize) {
            throw Error::geterror(125);
        }
        idtable.table[idtable.size++] = entry;
    }

    Entry GetEntry(IdTable& idtable, int n) {
        if (idtable.table == nullptr || n < 0 || n >= idtable.size) {
            throw Error::geterror(0);
        }
        return idtable.table[n];
    }

    int IsId(IdTable& idtable, const char* id) {
        if (id == nullptr || idtable.table == nullptr) {
            return TI_NULLIDX;
        }

        for (int i = 0; i < idtable.size; ++i) {
            if (idtable.table[i].idtype != L && strcmp(idtable.table[i].id, id) == 0) {
                return i;
            }
        }
        return TI_NULLIDX;
    }

    void Delete(IdTable& idtable) {
        delete[] idtable.table;
        idtable.table = nullptr;
        idtable.size = 0;
        idtable.maxsize = 0;
    }
}
