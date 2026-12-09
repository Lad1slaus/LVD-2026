#include "Asm.h"

#include <cstdio>
#include <sstream>
#include <string>

#include "Error.h"
#include "LT.h"

namespace Asm {
    namespace {
     
        std::string formatOperand(const char* pattern, int index) {              // Подставляет число в шаблон адреса.
            char buffer[48];
            sprintf_s(buffer, pattern, index);
            return std::string(buffer);
        }

        struct Gen {
            const IT::IdTable& idtable;
            const Sem::Result& semantics;
            const std::vector<const Tree::Node*>& globalDeclarations;
            std::vector<std::string> storage;
            std::ostringstream asmText;
            std::ostringstream fnText;
            int labelCounter = 0;
            int nextLocal = 0;
            int maxLocal = 0;
            std::string returnLabel;
        };

        struct FunctionPlan {
            std::string name;
            int frameSize;
            std::string body;
            std::string returnLabel;
        };

        void EmitExpression(Gen& gen, const Tree::Node& node);


        bool IsNonterminal(const Tree::Node& node) {
            return !Tree::isTerminal(node);
        }


        void Emit(Gen& gen, const std::string& text) {
            gen.asmText << text << '\n';
        }


        void EmitLine(Gen& gen, const std::string& text) {
            gen.fnText << "    " << text << '\n';
        }

 
        std::string NewLabel(Gen& gen) {
            char buffer[32];
            sprintf_s(buffer, "lvd_L%d", ++gen.labelCounter);
            return std::string(buffer);
        }

        std::string NewLocal(Gen& gen) {
            ++gen.nextLocal;
            if (gen.nextLocal > gen.maxLocal) {
                gen.maxLocal = gen.nextLocal;
            }
            return formatOperand("[ebp-%d]", 4 * gen.nextLocal);
        }


        int ResolveId(const Gen& gen, int position) {
            if (position < 0 || static_cast<size_t>(position) >= gen.semantics.resolution.size() ||
                gen.semantics.resolution[position] == TI_NULLIDX) {
                throw Error::geterror(1);
            }
            return gen.semantics.resolution[position];
        }


        std::string StorageOf(const Gen& gen, int ti) {                             // Возвращает назначенный адрес переменной.
            if (ti < 0 || static_cast<size_t>(ti) >= gen.storage.size() || gen.storage[ti].empty()) {
                throw Error::geterror(1);
            }
            return gen.storage[ti];
        }

        std::string CalleeName(const Gen& gen, int ti) {
            const IT::Entry& entry = gen.idtable.table[ti];
            const std::string name(entry.id);
            if (name == "isqrt") {
                return "lvd_isqrt";
            }
            if (name == "gcd") {
                return "lvd_gcd";
            }
            char buffer[32];
            sprintf_s(buffer, "lvd_f%d", ti);
            return std::string(buffer);
        }


        std::string IntLiteral(int value) {
            char buffer[24];
            sprintf_s(buffer, "%d", value);
            return std::string(buffer);
        }

        std::string LiteralText(const Gen& gen, int ti) {
            const IT::Entry& entry = gen.idtable.table[ti];
            if (entry.iddatatype == IT::CHAR) {
                return IntLiteral(static_cast<int>(entry.value.vchar));
            }
            return IntLiteral(static_cast<int>(entry.value.vint));
        }

        // Аргументы вычисляются слева направо и сохраняются во временных ячейках.
        void EmitArguments(Gen& gen, const Tree::Node& arguments, std::vector<std::string>& slots) {
            const Tree::Node* current = &arguments;
            while (current != nullptr && !current->children.empty()) {
                EmitExpression(gen, *current);
                const std::string slot = NewLocal(gen);
                EmitLine(gen, "mov dword ptr " + slot + ", eax");
                slots.push_back(slot);

                const size_t comma = Tree::findLabel(*current, LEX_COMMA);
                if (comma < current->children.size() && comma + 1 < current->children.size()) {
                    current = &current->children[comma + 1];
                }
                else {
                    current = nullptr;
                }
            }
        }

        // Записывает передачу аргументов, вызов и очистку стека.
        void EmitCall(Gen& gen, const Tree::Node& callNode) {
            const int ti = ResolveId(gen, callNode.children[0].position);
            const int savedLocal = gen.nextLocal;

            std::vector<std::string> slots;
            if (callNode.children.size() > 2 && IsNonterminal(callNode.children[2])) {
                EmitArguments(gen, callNode.children[2], slots);
            }

            for (size_t i = slots.size(); i > 0; --i) {
                EmitLine(gen, "push dword ptr " + slots[i - 1]);
            }
            EmitLine(gen, "call " + CalleeName(gen, ti));
            if (!slots.empty()) {
                EmitLine(gen, "add esp, " + std::to_string(4 * slots.size()));
            }
            gen.nextLocal = savedLocal;
        }

        // Основная часть выражения оставляет результат в EAX.
        void EmitHead(Gen& gen, const Tree::Node& node) {
            const Tree::Node& first = node.children[0];

            if (Tree::isLabel(first, LEX_ID)) {
                if (node.children.size() > 1 && Tree::isLabel(node.children[1], LEX_LEFTHESIS)) {
                    EmitCall(gen, node);
                    return;
                }
                EmitLine(gen, "mov eax, dword ptr " + StorageOf(gen, ResolveId(gen, first.position)));
                return;
            }

            if (Tree::isLabel(first, LEX_LITERAL)) {
                EmitLine(gen, "mov eax, " +
                    LiteralText(gen, ResolveId(gen, first.position)));
                return;
            }

            if (Tree::isLabel(first, LEX_LEFTHESIS)) {
                EmitExpression(gen, node.children[1]);
                return;
            }

            if (Tree::isLabel(first, LEX_PLUSPLUS) || Tree::isLabel(first, LEX_MINUSMINUS)) {
                const std::string slot = StorageOf(gen, ResolveId(gen, node.children[1].position));
                EmitLine(gen, std::string(Tree::isLabel(first, LEX_PLUSPLUS) ? "inc" : "dec") +
                    " dword ptr " + slot);
                EmitLine(gen, "mov eax, dword ptr " + slot);
                return;
            }

            if (Tree::isLabel(first, LEX_TILDE)) {
                EmitExpression(gen, node.children[1]);
                EmitLine(gen, "not eax");
                return;
            }

            throw Error::geterror(1);
        }

        // Генерирует выражение с результатом в EAX.
        void EmitExpression(Gen& gen, const Tree::Node& node) {
            const size_t question = Tree::findLabel(node, LEX_QUESTION);
            if (question >= node.children.size()) {
                EmitHead(gen, node);
                return;
            }

            const std::string elseLabel = NewLabel(gen);
            const std::string endLabel = NewLabel(gen);

            EmitHead(gen, node);
            EmitLine(gen, "test eax, eax");
            EmitLine(gen, "jz " + elseLabel);

            const auto promotion = gen.semantics.ternaryPromotion[node.children[question].position];
            EmitExpression(gen, node.children[question + 1]);
            if (promotion == Sem::CharPromotion::Then) {
                EmitLine(gen, "movzx eax, al");
            }
            EmitLine(gen, "jmp " + endLabel);

            EmitLine(gen, elseLabel + ":");
            EmitExpression(gen, node.children[question + 3]);
            if (promotion == Sem::CharPromotion::Else) {
                EmitLine(gen, "movzx eax, al");
            }
            EmitLine(gen, endLabel + ":");
        }

        // Генерирует код операторов блока.
        void EmitStatements(Gen& gen, const Tree::Node& remainder) {
            const Tree::Node* current = &remainder;
            while (current != nullptr && !current->children.empty()) {
                const Tree::Node& node = *current;
                const Tree::Node& first = node.children[0];

                switch (first.symbol) {
                case LEX_RIGHTBRACE:
                    return;
                case LEX_UINT:
                case LEX_CHAR:
                {
                    const int ti = ResolveId(gen, node.children[1].position);
                    const std::string slot = NewLocal(gen);
                    gen.storage[ti] = slot;

                    const size_t assignIndex = Tree::findLabel(node, LEX_ASSIGN);
                    if (assignIndex < node.children.size() && assignIndex + 1 < node.children.size()) {
                        EmitExpression(gen, node.children[assignIndex + 1]);
                    }
                    else {
                        EmitLine(gen, "xor eax, eax");
                    }
                    EmitLine(gen, "mov dword ptr " + slot + ", eax");
                    break;
                }
                case LEX_ID:
                    if (node.children.size() > 1 && Tree::isLabel(node.children[1], LEX_ASSIGN)) {
                        const int ti = ResolveId(gen, first.position);
                        EmitExpression(gen, node.children[2]);
                        EmitLine(gen, "mov dword ptr " + StorageOf(gen, ti) + ", eax");
                    }
                    else {
                        EmitCall(gen, node);
                    }
                    break;
                case LEX_INPUT:
                {
                    const Tree::Node& operand = node.children[2];
                    const int ti = ResolveId(gen, operand.position);
                    const IT::IDDATATYPE type = gen.idtable.table[ti].iddatatype;
                    EmitLine(gen, std::string("call ") + (type == IT::CHAR ? "lvd_read_c" : "lvd_read_u"));
                    EmitLine(gen, "mov dword ptr " + StorageOf(gen, ti) + ", eax");
                    break;
                }
                case LEX_OUTPUT:
                {
                    const IT::IDDATATYPE type = gen.semantics.outputTypes[node.children[2].children.front().position];
                    EmitExpression(gen, node.children[2]);
                    EmitLine(gen, "push eax");
                    EmitLine(gen, std::string("push offset ") + (type == IT::CHAR ? "lvd_fmt_c" : "lvd_fmt_u"));
                    EmitLine(gen, "call printf");
                    EmitLine(gen, "add esp, 8");
                    break;
                }
                case LEX_RETURN:
                    EmitExpression(gen, node.children[1]);
                    EmitLine(gen, "jmp " + gen.returnLabel);
                    break;
                case LEX_PLUSPLUS:
                case LEX_MINUSMINUS:
                {
                    const int ti = ResolveId(gen, node.children[1].position);
                    EmitLine(gen, std::string(Tree::isLabel(first, LEX_PLUSPLUS) ? "inc" : "dec") +
                        " dword ptr " + StorageOf(gen, ti));
                    break;
                }
                case LEX_IF:
                {
                    const std::string elseLabel = NewLabel(gen);
                    const std::string endLabel = NewLabel(gen);
                    EmitExpression(gen, node.children[2]);
                    EmitLine(gen, "test eax, eax");

                    const size_t elseIndex = Tree::findLabel(node, LEX_ELSE);
                    EmitLine(gen, "jz " + (elseIndex < node.children.size() ? elseLabel : endLabel));

                    EmitStatements(gen, node.children[4].children.back());
                    if (elseIndex < node.children.size()) {
                        EmitLine(gen, "jmp " + endLabel);
                        EmitLine(gen, elseLabel + ":");
                        EmitStatements(gen, node.children[elseIndex + 1].children.back());
                    }
                    EmitLine(gen, endLabel + ":");
                    break;
                }
                case LEX_LEFTBRACE:
                    EmitStatements(gen, node.children[1]);
                    break;
                default:
                    throw Error::geterror(1);
                }
                // Последний дочерний узел ведёт к оставшимся операторам блока.
                current = &node.children.back();
            }
        }

        // Объявляет глобальные переменные в секции данных.
        void EmitGlobals(Gen& gen, const std::vector<const Tree::Node*>& globals) {
            Emit(gen, ".data");
            for (const Tree::Node* declaration : globals) {
                const int ti = ResolveId(gen, (*declaration).children[1].position);
                char buffer[48];
                sprintf_s(buffer, "lvd_g%d dd 0", ti);
                Emit(gen, buffer);
            }
            Emit(gen, "");
        }

        // Готовит тело подпрограммы и вычисляет размер её кадра.
        FunctionPlan PrepareFunction(Gen& gen, const Tree::Node& node, bool isMain) {
            const bool isFunction = Tree::isLabel(node.children[0], LEX_FUNCTION);
            const int nameTi = ResolveId(gen, node.children[1].position);

            size_t index = 2;
            ++index;
            const Tree::Node* parameterList = nullptr;
            if (index < node.children.size() && IsNonterminal(node.children[index])) {
                parameterList = &node.children[index];
                ++index;
            }
            ++index;
            if (isFunction) {
                ++index;
                ++index;
            }
            const Tree::Node& body = node.children[index];

            gen.nextLocal = 0;
            gen.maxLocal = 0;
            gen.returnLabel = NewLabel(gen);
            gen.fnText.str(std::string());
            gen.fnText.clear();

            if (parameterList != nullptr) {
                // За сохранённым EBP и адресом возврата идут параметры.
                int parameterOffset = 8;
                const Tree::Node* current = parameterList;
                while (current != nullptr && !current->children.empty()) {
                    const int ti = ResolveId(gen, current->children[1].position);
                    gen.storage[ti] = formatOperand("[ebp+%d]", parameterOffset);
                    parameterOffset += 4;

                    const size_t comma = Tree::findLabel(*current, LEX_COMMA);
                    if (comma < current->children.size() && comma + 1 < current->children.size()) {
                        current = &current->children[comma + 1];
                    }
                    else {
                        current = nullptr;
                    }
                }
            }

            if (isMain) {
                for (const Tree::Node* declaration : gen.globalDeclarations) {
                    const size_t assignIndex = Tree::findLabel(*declaration, LEX_ASSIGN);
                    if (assignIndex < (*declaration).children.size() &&
                        assignIndex + 1 < (*declaration).children.size())
                    {
                        const int ti = ResolveId(gen, (*declaration).children[1].position);
                        EmitExpression(gen, (*declaration).children[assignIndex + 1]);
                        EmitLine(gen, "mov dword ptr " + StorageOf(gen, ti) + ", eax");
                    }
                }
            }

            EmitStatements(gen, body.children.back());
            if (!isFunction) {
                EmitLine(gen, "xor eax, eax");
            }
            const int frame = 4 * gen.maxLocal;

            std::string name;
            if (isMain) {
                name = "main";
            }
            else {
                char buffer[32];
                sprintf_s(buffer, "lvd_f%d", nameTi);
                name = buffer;
            }
            return {name, frame, gen.fnText.str(), gen.returnLabel};
        }

        // Назначает глобальные адреса и готовит планы подпрограмм.
        std::vector<FunctionPlan> PlanMemory(Gen& gen, const Tree::Program& program, const Tree::Node& main) {
            for (const Tree::Node* declaration : gen.globalDeclarations) {
                const int ti = ResolveId(gen, declaration->children[1].position);
                gen.storage[ti] = formatOperand("[lvd_g%d]", ti);
            }

            std::vector<FunctionPlan> functions;
            functions.reserve(program.definitions.size());
            for (const Tree::Node* definition : program.definitions) {
                if (definition != &main) {
                    functions.push_back(PrepareFunction(gen, *definition, false));
                }
            }
            functions.push_back(PrepareFunction(gen, main, true));
            return functions;
        }

        // Записывает пролог, тело и эпилог подпрограммы.
        void EmitFunction(Gen& gen, const FunctionPlan& function) {
            const std::string& name = function.name;
            const int frame = function.frameSize;
            Emit(gen, name + " proc");
            Emit(gen, "    push ebp");
            Emit(gen, "    mov  ebp, esp");
            if (frame >= 4096) {
                Emit(gen, "    mov  eax, " + IntLiteral(frame));
                Emit(gen, "    call _chkstk");
            }
            else if (frame != 0) {
                Emit(gen, "    sub  esp, " + IntLiteral(frame));
            }

            gen.asmText << function.body;
            Emit(gen, function.returnLabel + ":");
            Emit(gen, "    leave");
            Emit(gen, "    ret");
            Emit(gen, name + " endp");
            Emit(gen, "");
        }

        // Записывает процедуры ввода и встроенных функций в секцию .code.
        void EmitRuntime(Gen& gen) {
            Emit(gen, "\nlvd_fail proc");
            Emit(gen, "    push offset lvd_fmt_err");
            Emit(gen, "    call printf");
            Emit(gen, "    add  esp, 8");
            Emit(gen, "    push 1");
            Emit(gen, "    call exit");
            Emit(gen, "lvd_fail endp\n");

            Emit(gen, "lvd_read_u proc");
            Emit(gen, "    push ebx");
            Emit(gen, "    xor  ebx, ebx");
            Emit(gen, "lvd_read_u_skip:");
            Emit(gen, "    call getchar");
            Emit(gen, "    cmp  eax, -1");
            Emit(gen, "    je   lvd_read_u_fail");
            Emit(gen, "    cmp  eax, 32");
            Emit(gen, "    je   lvd_read_u_skip");
            Emit(gen, "    cmp  eax, 9");
            Emit(gen, "    jb   lvd_read_u_digit");
            Emit(gen, "    cmp  eax, 13");
            Emit(gen, "    jbe  lvd_read_u_skip");
            Emit(gen, "lvd_read_u_digit:");
            Emit(gen, "    sub  eax, '0'");
            Emit(gen, "    cmp  eax, 9");
            Emit(gen, "    ja   lvd_read_u_fail");
            Emit(gen, "    mov  ecx, eax");
            Emit(gen, "    mov  eax, ebx");
            Emit(gen, "    mov  edx, 10");
            Emit(gen, "    mul  edx");
            Emit(gen, "    test edx, edx");
            Emit(gen, "    jnz  lvd_read_u_fail");
            Emit(gen, "    add  eax, ecx");
            Emit(gen, "    jc   lvd_read_u_fail");
            Emit(gen, "    mov  ebx, eax");
            Emit(gen, "    call getchar");
            Emit(gen, "    cmp  eax, -1");
            Emit(gen, "    je   lvd_read_u_done");
            Emit(gen, "    cmp  eax, 32");
            Emit(gen, "    je   lvd_read_u_done");
            Emit(gen, "    cmp  eax, 9");
            Emit(gen, "    jb   lvd_read_u_digit");
            Emit(gen, "    cmp  eax, 13");
            Emit(gen, "    ja   lvd_read_u_digit");
            Emit(gen, "lvd_read_u_done:");
            Emit(gen, "    mov  eax, ebx");
            Emit(gen, "    pop  ebx");
            Emit(gen, "    ret");
            Emit(gen, "lvd_read_u_fail:");
            Emit(gen, "    push offset lvd_msg_u");
            Emit(gen, "    jmp  lvd_fail");
            Emit(gen, "lvd_read_u endp\n");

            Emit(gen, "lvd_read_c proc");
            Emit(gen, "    push offset lvd_charbuf");
            Emit(gen, "    push offset lvd_fmt_readc");
            Emit(gen, "    call scanf");
            Emit(gen, "    add  esp, 8");
            Emit(gen, "    cmp  eax, 1");
            Emit(gen, "    jne  lvd_read_c_fail");
            Emit(gen, "    movzx eax, byte ptr [lvd_charbuf]");
            Emit(gen, "    cmp  eax, 32");
            Emit(gen, "    jb   lvd_read_c_fail");
            Emit(gen, "    cmp  eax, 126");
            Emit(gen, "    ja   lvd_read_c_fail");
            Emit(gen, "    ret");
            Emit(gen, "lvd_read_c_fail:");
            Emit(gen, "    push offset lvd_msg_c");
            Emit(gen, "    jmp  lvd_fail");
            Emit(gen, "lvd_read_c endp\n");

            Emit(gen, "lvd_isqrt proc");
            Emit(gen, "    xor  ecx, ecx");
            Emit(gen, "lvd_isqrt_loop:");
            Emit(gen, "    inc  ecx");
            Emit(gen, "    mov  eax, dword ptr [esp+4]");
            Emit(gen, "    xor  edx, edx");
            Emit(gen, "    div  ecx");
            Emit(gen, "    cmp  ecx, eax");
            Emit(gen, "    jbe  lvd_isqrt_loop");
            Emit(gen, "    lea  eax, [ecx-1]");
            Emit(gen, "    ret");
            Emit(gen, "lvd_isqrt endp\n");

            Emit(gen, "lvd_gcd proc");
            Emit(gen, "    mov  eax, dword ptr [esp+4]");
            Emit(gen, "    mov  ecx, dword ptr [esp+8]");
            Emit(gen, "lvd_gcd_loop:");
            Emit(gen, "    test ecx, ecx");
            Emit(gen, "    jz   lvd_gcd_done");
            Emit(gen, "    xor  edx, edx");
            Emit(gen, "    div  ecx");
            Emit(gen, "    mov  eax, ecx");
            Emit(gen, "    mov  ecx, edx");
            Emit(gen, "    jmp  lvd_gcd_loop");
            Emit(gen, "lvd_gcd_done:");
            Emit(gen, "    ret");
            Emit(gen, "lvd_gcd endp\n");
        }

        // Собирает заголовок, секции данных и кода в единый листинг.
        std::string GenerateAsm(Gen& gen, const std::vector<FunctionPlan>& functions) {
            Emit(gen, ".686");
            Emit(gen, ".model flat, c");
            Emit(gen, "option casemap:none");
            Emit(gen, "");
            Emit(gen, "includelib libcmt.lib");
            Emit(gen, "includelib libucrt.lib");
            Emit(gen, "includelib libvcruntime.lib");
            Emit(gen, "includelib legacy_stdio_definitions.lib");
            Emit(gen, "includelib kernel32.lib");
            Emit(gen, "");
            Emit(gen, "extern printf:proc");
            Emit(gen, "extern scanf:proc");
            Emit(gen, "extern getchar:proc");
            Emit(gen, "extern exit:proc");
            Emit(gen, "extern _chkstk:proc");
            Emit(gen, "");

            EmitGlobals(gen, gen.globalDeclarations);

            Emit(gen, "lvd_fmt_u      db \"%u\", 10, 0");
            Emit(gen, "lvd_fmt_c      db \"%c\", 10, 0");
            Emit(gen, "lvd_fmt_readc  db \" %c\", 0");
            Emit(gen, "lvd_fmt_err    db \"R401: %s\", 10, 0");
            Emit(gen, "lvd_msg_u      db \"cannot read unsigned int value\", 0");
            Emit(gen, "lvd_msg_c      db \"cannot read printable ASCII character\", 0");
            Emit(gen, "lvd_charbuf    db 0");
            Emit(gen, "");
            Emit(gen, ".code");
            Emit(gen, "public main");
            EmitRuntime(gen);

            for (const FunctionPlan& function : functions) {
                EmitFunction(gen, function);
            }

            Emit(gen, "end");
            return gen.asmText.str();
        }
    }

    // Запускает подготовку подпрограмм и возвращает листинг MASM.
    Result generate(const Tree::Program& program, const Tree::Node& main,
        const IT::IdTable& idtable, const Sem::Result& semantics)
    {
        Gen gen{idtable, semantics, program.globals, std::vector<std::string>(idtable.size)};
        const auto functions = PlanMemory(gen, program, main);
        return {GenerateAsm(gen, functions)};
    }
}
