#include "GRB.h"
#include "LT.h"

namespace GRB {
    short getNextChain(const Rule& rule, GRBALPHABET terminal, short index) {
        while (index < static_cast<short>(rule.chains.size()) && rule.chains[index].front() != terminal) {
            ++index;
        }
        return index < static_cast<short>(rule.chains.size()) ? index : -1;
    }

    std::string getCRule(const Rule& rule, short index) {
        std::string text(1, alphabet_to_char(rule.nn));
        text += "->";
        for (GRBALPHABET symbol : rule.chains[index]) {
            text += alphabet_to_char(symbol);
        }
        return text;
    }

    short getRule(const Greibach& grammar, GRBALPHABET left) {
        short index = 0;
        while (index < static_cast<short>(grammar.rules.size()) && grammar.rules[index].nn != left) {
            ++index;
        }
        return index < static_cast<short>(grammar.rules.size()) ? index : -1;
    }

    Greibach getGreibach() {
        const GRBALPHABET nS = N('S');
        const GRBALPHABET nK = N('K');
        const GRBALPHABET nB = N('B');
        const GRBALPHABET nR = N('R');
        const GRBALPHABET nP = N('P');
        const GRBALPHABET nV = N('V');
        const GRBALPHABET nE = N('E');
        const GRBALPHABET nA = N('A');

        const GRBALPHABET tFunction = T(LEX_FUNCTION);
        const GRBALPHABET tProcedure = T(LEX_PROCEDURE);
        const GRBALPHABET tReturn = T(LEX_RETURN);
        const GRBALPHABET tIf = T(LEX_IF);
        const GRBALPHABET tElse = T(LEX_ELSE);
        const GRBALPHABET tInput = T(LEX_INPUT);
        const GRBALPHABET tOutput = T(LEX_OUTPUT);
        const GRBALPHABET tId = T(LEX_ID);
        const GRBALPHABET tLiteral = T(LEX_LITERAL);
        const GRBALPHABET tIncrement = T(LEX_PLUSPLUS);
        const GRBALPHABET tDecrement = T(LEX_MINUSMINUS);
        const GRBALPHABET tTilde = T(LEX_TILDE);
        const GRBALPHABET tQuestion = T(LEX_QUESTION);
        const GRBALPHABET tAssign = T(LEX_ASSIGN);
        const GRBALPHABET tOpen = T(LEX_LEFTHESIS);
        const GRBALPHABET tClose = T(LEX_RIGHTHESIS);
        const GRBALPHABET tBlockOpen = T(LEX_LEFTBRACE);
        const GRBALPHABET tBlockClose = T(LEX_RIGHTBRACE);
        const GRBALPHABET tComma = T(LEX_COMMA);
        const GRBALPHABET tSemicolon = T(LEX_SEMICOLON);
        const GRBALPHABET tColon = T(LEX_COLON);

        const std::vector<GRBALPHABET> types = { T(LEX_UINT), T(LEX_CHAR) };

        const std::vector<Chain> heads{
            { tId, tOpen, nA, tClose },
            { tId, tOpen, tClose },
            { tId },
            { tLiteral },
            { tOpen, nE, tClose },
            { tIncrement, tId },
            { tDecrement, tId },
            { tTilde, nV },
        };

        const auto extend = [](Chain chain, const std::vector<GRBALPHABET>& tail) {
            for (const auto symbol : tail) {
                chain.push_back(symbol);
            }
            return chain;
        };

        const std::vector<GRBALPHABET> conditionalTail = { tQuestion, nE, tColon, nE };
        const std::vector<GRBALPHABET> listTail = { tComma, nA };

        std::vector<Chain> eChains;
        for (const Chain& head : heads) {
            eChains.push_back(head);
            eChains.push_back(extend(head, conditionalTail));
        }

        std::vector<Chain> aChains;
        for (const Chain& head : heads) {
            const Chain withSuffix = extend(head, conditionalTail);
            aChains.push_back(head);
            aChains.push_back(extend(head, listTail));
            aChains.push_back(withSuffix);
            aChains.push_back(extend(withSuffix, listTail));
        }

        const std::vector<Chain> bChains = {
            { tBlockOpen, nR }
        };

        std::vector<Chain> rChains;
        for (GRBALPHABET type : types) {
            rChains.push_back({ type, tId, tSemicolon, nR });
            rChains.push_back({ type, tId, tAssign, nE, tSemicolon, nR });
        }
        rChains.push_back({ tBlockClose });
        rChains.push_back({ tId, tAssign, nE, tSemicolon, nR });
        rChains.push_back({ tId, tOpen, nA, tClose, tSemicolon, nR });
        rChains.push_back({ tId, tOpen, tClose, tSemicolon, nR });
        rChains.push_back({ tInput, tOpen, tId, tClose, tSemicolon, nR });
        rChains.push_back({ tOutput, tOpen, nE, tClose, tSemicolon, nR });
        rChains.push_back({ tReturn, nE, tSemicolon, nR });
        rChains.push_back({ tIncrement, tId, tSemicolon, nR });
        rChains.push_back({ tDecrement, tId, tSemicolon, nR });
        rChains.push_back({ tIf, tOpen, nE, tClose, nB, nR });
        rChains.push_back({ tIf, tOpen, nE, tClose, nB, tElse, nB, nR });
        rChains.push_back({ tBlockOpen, nR, nR });

        std::vector<Chain> pChains;
        for (GRBALPHABET type : types) {
            pChains.push_back({ type, tId });
            pChains.push_back({ type, tId, tComma, nP });
        }

        const auto functionWithParameters = [&](GRBALPHABET type) {
            return Chain{ tFunction, tId, tOpen, nP, tClose, tColon, type, nB };
        };
        const auto functionWithoutParameters = [&](GRBALPHABET type) {
            return Chain{ tFunction, tId, tOpen, tClose, tColon, type, nB };
        };
        const Chain procedureWithParameters{ tProcedure, tId, tOpen, nP, tClose, nB };
        const Chain procedureWithoutParameters{ tProcedure, tId, tOpen, tClose, nB };

        std::vector<Chain> kChains;
        for (GRBALPHABET type : types) {
            const Chain withParameters = functionWithParameters(type);
            const Chain withoutParameters = functionWithoutParameters(type);
            kChains.push_back(withParameters);
            kChains.push_back(extend(withParameters, { nK }));
            kChains.push_back(withoutParameters);
            kChains.push_back(extend(withoutParameters, { nK }));
        }
        kChains.push_back(procedureWithParameters);
        kChains.push_back(extend(procedureWithParameters, { nK }));
        kChains.push_back(procedureWithoutParameters);
        kChains.push_back(extend(procedureWithoutParameters, { nK }));

        std::vector<Chain> sChains;
        for (GRBALPHABET type : types) {
            sChains.push_back({ type, tId, tSemicolon, nS });
            sChains.push_back({ type, tId, tAssign, nE, tSemicolon, nS });
        }
        for (const auto& chain : kChains) {
            sChains.push_back(chain);
        }

        return { nS, T('$'), {
            { nS, 600, sChains },
            { nK, 605, kChains },
            { nB, 603, bChains },
            { nR, 601, rChains },
            { nP, 605, pChains },
            { nV, 604, heads },
            { nE, 604, eChains },
            { nA, 604, aChains }
        } };
    }
}
