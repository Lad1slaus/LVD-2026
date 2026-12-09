#include <algorithm>
#include <iostream>
#include <vector>
#include <memory>
#include <string>

#include "Error.h"
#include "Parm.h"
#include "Log.h"
#include "In.h"
#include "Out.h"
#include "LT.h"
#include "IT.h"
#include "Lex.h"
#include "GRB.h"
#include "MFST.h"
#include "Tree.h"
#include "Sem.h"
#include "Polish.h"
#include "Asm.h"

static void printTree(const std::string& tree) {
    if (!tree.empty()) std::cout << "\nДерево разбора:\n" << tree;
}

int wmain(int argc, wchar_t* argv[]) {
    std::ios_base::sync_with_stdio(false);
    std::cout.tie(nullptr);

    Log::setupConsole();

    Log::LOG log = Log::INITLOG;
    Parm::PARM parm = {};
    bool parmReady = false;
    int exitCode = 0;
    std::string treeText;

    try {
        parm = Parm::getparm(argc, argv);
        parmReady = true;

        log = Log::getlog(parm.log);
        Log::WriteLog(log);
        Log::WriteParm(log, parm);

        In::IN input = In::getin(parm.in);
        std::unique_ptr<char[]> inputOwner(input.text);
        std::unique_ptr<int[]> columnsOwner(input.sourceColumns);
        Log::WriteIn(log, input);
        Log::WriteSource(log, input);

        LT::LexTable lextable = LT::Create(LT_MAXSIZE);
        std::unique_ptr<LT::Entry[]> lexOwner(lextable.table);
        IT::IdTable idtable = IT::Create(TI_MAXSIZE);
        std::unique_ptr<IT::Entry[]> idOwner(idtable.table);

        Lexer::lexicalAnalysis(input, lextable, idtable);
        Log::WriteLexTable(log, lextable, idtable);
        Log::WriteIdTable(log, idtable);

        GRB::Greibach grammar = GRB::getGreibach();
        LEX::LEX lexical = { lextable, idtable };

        {
            int chains = 0;
            for (const GRB::Rule& rule : grammar.rules) {
                chains += static_cast<int>(rule.chains.size());
            }
            Log::WriteLine(log, ("---- Грамматика: правил " + std::to_string(grammar.rules.size()) +
                ", цепочек " + std::to_string(chains) + " ----").c_str());
        }

        Tree::Node tree;
        {
            MFST::Mfst parser = MFST::create(lexical, grammar);
            if (!MFST::start(parser)) {
                MFST::printDiagnosis(parser);
                throw parser.lastError;
            }
            tree = parser.tree;
        }

        Tree::dump(tree, treeText);
        Log::WriteLine(log, "");
        Log::WriteLine(log, "---- Дерево разбора ----");
        Log::WriteLine(log, treeText.c_str());
        Log::WriteLine(log, "");

        std::string treeEdges;
        Tree::dumpEdges(tree, treeEdges);
        Log::WriteLine(log, "---- Граф дерева разбора (DOT) ----");
        Log::WriteLine(log, "digraph LVDParseTree {");
        Log::WriteLine(log, treeEdges.c_str());
        Log::WriteLine(log, "}");
        Log::WriteLine(log, "");

        Log::WriteLine(log, "---- Семантический анализ ----");
        const Tree::Program program = Tree::collectProgram(tree);
        const Sem::Result semantics = Sem::analysis(program, lextable, idtable);
        printTree(treeText);
        treeText.clear();
        for (const Error::ERROR& warning : semantics.warnings) {
            Log::WriteDiagnostic(log, warning);
            std::cerr << Error::format(warning) << '\n';
        }
        Log::WriteLine(log, "Семантических ошибок не обнаружено");
        Log::WriteIdTable(log, idtable);

        Log::WriteLine(log, "---- Обратная польская запись ----");
        Polish::Converter poliz = Polish::create(lextable, idtable, std::string_view(input.text, input.size));
        Polish::convertProgram(program, *semantics.main, poliz);

        for (int start : Polish::order(poliz)) {
            const std::string sourceExpression = "Выражение: " + Polish::originalText(poliz, start);
            const std::string postfix = "ПОЛИЗ: " + Polish::text(poliz, start);
            Log::WriteLine(log, sourceExpression.c_str());
            Log::WriteLine(log, postfix.c_str());
        }

        std::cout << "\nОбратная польская запись (ПОЛИЗ):\n";
        auto expressions = Polish::order(poliz);
        std::sort(expressions.begin(), expressions.end());
        for (int start : expressions) {
            std::cout << "ПОЛИЗ: " << Polish::text(poliz, start, true) << '\n'
                << start << ": польская запись построена\n";
        }

        Log::WriteLine(log, "");
        Log::WriteLine(log, "---- Результат генерации кода MASM x86 ----");
        const Asm::Result generated = Asm::generate(program, *semantics.main, idtable, semantics);
        Log::WriteLine(log, generated.code.c_str());

        Out::writeCode(parm.out, generated.code);
        Log::WriteLine(log, "Компиляция завершена успешно.");
        std::cout << "Компиляция завершена успешно.\n";
    }
    catch (Error::ERROR error) {
        printTree(treeText);
        Log::WriteDiagnostic(log, error);
        std::cerr << Error::format(error) << '\n';
        if (parmReady) {
            try {
                Out::writeError(parm.out, error);
            }
            catch (const Error::ERROR& nested) {
                Log::WriteDiagnostic(log, nested);
            }
        }
        exitCode = 1;
    }
    catch (const std::exception& error) {
        printTree(treeText);
        std::cerr << "Необработанное исключение: " << error.what() << std::endl;
        exitCode = 1;
    }

    if (exitCode != 0) std::cerr << "Компиляция завершена с ошибкой.\n";
    Log::Close(log);
    return exitCode;
}
