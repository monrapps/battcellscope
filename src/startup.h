// Início com o Windows. No pacote da loja usa a tarefa declarada no manifesto; fora dele,
// a chave Run do Registro, que dentro do pacote ficaria isolada e não teria efeito.
#pragma once

namespace startup {

enum class State {
    Off,
    On,
    Blocked,  // o usuário desativou nas Configurações, e só lá pode reativar
};

// Argumento de linha de comando que pede para abrir só o ícone, sem o painel.
inline constexpr wchar_t kQuietArgument[] = L"--bandeja";

// Verdadeiro se foi o Windows que abriu o app, e não o usuário.
bool launchedByWindows(const wchar_t* commandLine);

State state();
State set(bool enabled);  // devolve o estado resultante

}  // namespace startup
