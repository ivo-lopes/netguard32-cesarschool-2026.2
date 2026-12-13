#pragma once
#include "mail.hpp"

namespace config {
// Preencha somente em config.local.hpp. SSID vazio desativa a conexão.
// Exemplos fictícios de SSID e senha: "Aula-Ficticia" e "somente-exemplo".
constexpr char ssid[] = "";
constexpr char password[] = "";
constexpr ng::Mail mail{
    "", 0,       // Host e porta de submissão com TLS implícito
    "", "",      // Usuário e senha ou senha de aplicativo (AUTH PLAIN)
    "placa@example.invalid", "aluno@example.invalid",
    "",          // CA raiz em PEM. Use uma string C++ bruta multilinha.
    ""           // Servidor de hora autorizado
};
// Parâmetros da varredura ativa de IPs (até /24 = 254 hosts) e portas TCP.
constexpr ng::ScanConfig scan{};
} // namespace config
