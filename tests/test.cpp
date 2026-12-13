#include "mail.hpp"
#include "platform.hpp"
#include <cassert>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

using namespace ng;
using Bytes = std::vector<uint8_t>;
constexpr Wifi wifi{"WPA2", 6, -57, "802.11n HT20", 2150};
constexpr uint32_t base = 0xc0000200; // TEST-NET-1 (192.0.2.0/24)
constexpr Mail example{"smtp.example.invalid", 1, "demo", "simulado", "placa@example.invalid",
                       "aluno@example.invalid", "-----BEGIN CERTIFICATE-----", "tempo.example.invalid"};

struct Packet {
    Bytes b = {0,0,0x84,0, 0,0, 0,0, 0,0, 0,0};
    void label(std::string text) {
        b.push_back(uint8_t(text.size()));
        b.insert(b.end(), text.begin(), text.end());
    }
    void ptr(std::string kind, uint8_t ttl = 60) {
        ++b[7];
        uint8_t offset = uint8_t(b.size());
        label(kind); label("_tcp"); label("local");
        b.insert(b.end(), {0, 0,12, 0,1, 0,0,0,ttl, 0,8});
        label("svcX9"); // Identificador fictício detectável no teste de privacidade de nomes.
        b.insert(b.end(), {0xc0, offset});
    }
    Datagram from(unsigned i) const {
        return {base+i, multicast, base+200, mdnsPort, b.data(), b.size()};
    }
};

struct Fake : Channel {
    std::string input = "220 pronto\r\n250-teste\r\n250 AUTH LOGIN PLAIN\r\n"
                        "235 ok\r\n250 ok\r\n250 ok\r\n354 dados\r\n";
    std::string out;
    size_t pos = 0, limit = 150000;
    bool live = true;
    int readByte() override { return pos == input.size() ? -1 : input[pos++]; }
    bool healthy() override { return live; }
    bool write(const char *s, size_t n) override {
        if (out.size()+n > limit) return false;
        out.append(s,n);
        return true;
    }
};

struct Screen : Panel {
    std::string text;
    std::string lines[4];
    bool begin() override { return true; }
    bool draw(const char *a, const char *b, const char *c, const char *d) override {
        lines[0] = a; lines[1] = b; lines[2] = c; lines[3] = d;
        text = lines[0] + "\n" + lines[1] + "\n" + lines[2] + "\n" + lines[3];
        return true;
    }
    bool healthy() override { return true; }
    const char *cancelHint() override { return "Toque"; }
    Key key() override { return Key::released; }
    bool has(const char *s) const { return text.find(s) != std::string::npos; }
};

void save(const char *name, const Report &r) {
    Fake sink;
    assert(json(r, sink) && fits(r, sink.out.size()) && !fits(r, sink.out.size()-1));
    std::ofstream(name) << sink.out;
}

void parser() {
    Packet p;
    p.ptr("_ipp");
    uint8_t mask = 0;
    assert(serviceResponse(p.from(1), mask) && mask == printing);
    for (size_t i = 0; i < p.b.size(); ++i) {
        auto part = p.from(1);
        part.size = i;
        assert(!serviceResponse(part, mask));
    }
    assert(!serviceResponse(p.from(200),mask));
    auto d = p.from(1);
    d.destination = d.self;
    assert(!serviceResponse(d,mask));
    d.destination = multicast;
    d.sourcePort++;
    assert(!serviceResponse(d,mask));
    p.b[2] = 0;
    assert(!serviceResponse(p.from(1), mask));
    p.b[2] = 0x84;
    p.b[12] = 0xc0; p.b[13] = 12;
    assert(!serviceResponse(p.from(1),mask));
    Packet goodbye;
    goodbye.ptr("_ipp", 0);
    assert(!serviceResponse(goodbye.from(1), mask));
    goodbye.ptr("_AirPlay");
    assert(serviceResponse(goodbye.from(1), mask) && mask == media);
    Packet txt;
    txt.b[7] = 1;
    txt.label("privado"); txt.label("_ipp"); txt.label("_tcp"); txt.label("local");
    txt.b.insert(txt.b.end(), {0, 0,16, 128,1, 0,0,0,60, 0,4, 3,'a','=','b'});
    assert(serviceResponse(txt.from(1), mask) && mask == printing);
    txt.b[txt.b.size()-4] = 9;
    assert(!serviceResponse(txt.from(1), mask));
    Packet srv;
    srv.b[11] = 1;
    srv.label("privado"); srv.label("_raop"); srv.label("_tcp"); srv.label("local");
    srv.b.insert(srv.b.end(), {0, 0,33, 128,1, 0,0,0,60, 0,9, 0,0,0,0,0,1,1,'a',0});
    assert(serviceResponse(srv.from(2), mask) && mask == media);
    Packet address;
    address.b[7] = 1;
    address.label("nome"); address.label("local");
    address.b.insert(address.b.end(), {0, 0,1, 0,1, 0,0,0,60, 0,4, 0,0,0,0});
    assert(!serviceResponse(address.from(2), mask));
}

void button() {
    constexpr auto up = Key::released, down = Key::confirm;
    Consent held;
    held.poll(0,down,true);
    assert(held.poll(2500,down,true) == Decision::waiting);
    held.poll(2600,up,true);
    held.poll(2650,up,true);
    held.poll(2700,down,true);
    held.poll(2710,up,true);
    held.poll(2730,down,true);
    held.poll(2770,down,true);
    assert(held.poll(4729,down,true) == Decision::waiting);
    assert(held.poll(4730,down,true) == Decision::approved);
    assert(held.poll(6000,down,true) == Decision::blocked);
    Consent reset;
    assert(reset.poll(0,down,true) == Decision::waiting);
    assert(reset.poll(30000,down,true) == Decision::expired);
    Consent tap;
    tap.poll(0,up,true);
    tap.poll(40,up,true);
    tap.poll(60,down,true);
    tap.poll(100,down,true);
    tap.poll(160,up,true);
    assert(tap.poll(200,up,true) == Decision::cancelled);
    assert(tap.poll(4000,down,true) == Decision::cancelled);
    Consent failure;
    failure.poll(0,up,true);
    failure.poll(40,up,true);
    failure.poll(100,down,true);
    failure.poll(140,down,true);
    assert(failure.poll(2140,down,false) == Decision::blocked);
    Consent absent;
    assert(absent.poll(0,Key::fault,true) == Decision::blocked);
}

namespace ng {
uint32_t clockMs = 0, attempts = 0;
uint32_t nowMs() { return clockMs; }
void pauseMs(unsigned ms) { clockMs += ms; }
bool online() { return true; }
const char *submit(const Mail &, const Report &, Panel &) {
    ++attempts;
    return "Simulado";
}
}

void prompt(const Report &r) {
    struct Operator : Screen {
        unsigned releaseAt = 2500, failureAt = 40000;
        bool hasKey = true;
        Key key() override {
            return nowMs() >= 100 && nowMs() < releaseAt ? Key::confirm : Key::released;
        }
        const char *cancelHint() override { return hasKey ? "Toque" : nullptr; }
        bool healthy() override { return nowMs() < failureAt; }
    } panel;
    const auto run = [&](const Mail &mail) {
        clockMs = 0;
        return std::string(offer(panel, true, r, mail));
    };
    panel.hasKey = false;
    assert(run(example).find("Sem botão") == 0);
    panel.hasKey = true;
    auto missing = example;
    missing.host = "";
    assert(run(missing).find("pendente") != std::string::npos);
    panel.failureAt = 1300;
    assert(run(example) == "Envio bloqueado");
    panel.failureAt = 40000;
    panel.releaseAt = 0;
    assert(run(example) == "Tempo esgotado" && clockMs == 30000);
    assert(panel.has(example.recipient));
    panel.releaseAt = 300;
    assert(run(example) == "Envio cancelado");
    assert(attempts == 0);
    panel.releaseAt = 4000;
    assert(run(example) == "Simulado" && attempts == 1 && clockMs == 2100);
}

void delivery(const Report &report) {
    Fake server;
    server.input += "250 aceito\r\n";
    assert(smtp(server, example, report) == Delivery::accepted);
    // Vetor de teste AUTH PLAIN gerado independentemente com a conta fictícia.
    assert(server.out.find("AUTH PLAIN AGRlbW8Ac2ltdWxhZG8=\r\n") != std::string::npos);
    assert(server.out.find("simulado") == std::string::npos);
    const auto begin = server.out.find("DATA\r\n");
    const auto end = server.out.find("\r\n.\r\nQUIT\r\n");
    assert(begin < end && end != std::string::npos);
    assert(server.out.find("DATA\r\n", begin+1) == std::string::npos);
    std::ofstream("message.eml",std::ios::binary) << server.out.substr(begin+6, end+2-(begin+6));
    Fake authError;
    authError.input = "220 pronto\r\n250 AUTH PLAIN\r\n535 negado\r\n";
    assert(smtp(authError,example,report) == Delivery::authRejected);
    assert(authError.out.find("MAIL FROM") == std::string::npos);
    Fake recipientError;
    recipientError.input = "220 pronto\r\n250 AUTH PLAIN\r\n235 ok\r\n250 ok\r\n550 negado\r\n";
    assert(smtp(recipientError,example,report) == Delivery::recipientRejected);
    assert(recipientError.out.find("DATA") == std::string::npos);
    Fake rejected;
    rejected.input += "550 recusado\r\n";
    assert(smtp(rejected,example,report) == Delivery::failed);
    Fake lost;
    assert(smtp(lost,example,report) == Delivery::uncertain);
    Fake interrupted;
    interrupted.limit = 1300;
    assert(smtp(interrupted,example,report) == Delivery::failed);
    assert(interrupted.out.find("\r\n.\r\n") == std::string::npos);
    Fake blocked;
    blocked.live = false;
    assert(smtp(blocked,example,report) == Delivery::failed && blocked.out.empty());
    Fake noAuth;
    noAuth.input = "220 ok\r\n250 ok\r\n";
    assert(smtp(noAuth,example,report) == Delivery::failed);
    assert(noAuth.out.find("AUTH") == std::string::npos);
    auto invalid = example;
    invalid.port = 0;
    assert(!invalid.ready());
}

void sampleLink(Observation &obs) {
    // Série fictícia. Dois pedidos consecutivos sem resposta.
    obs.startGateway(Gateway::started);
    for (unsigned i = 0; i < signalSlots; ++i) obs.recordSignal(i * 1000, -59 + int(i % 5));
    constexpr int rtt[] = {2, 4, 6, 4, 4};
    for (unsigned i = 0; i < echoSlots; ++i)
        obs.recordEcho(i, i == 8 || i == 9 ? -1 : rtt[i % 5] + 1);
}

void sampleScan(Observation &obs) {
    assert(obs.beginScan(base + 200, 0xffffff00u, base + 254, defaults::scan));
    obs.countIpProbe(253);
    // Inserções fora de ordem para exercitar busca binária e inserção ordenada.
    assert(obs.recordHost(base + 254, viaIcmp | viaArp, 5));
    assert(obs.recordHost(base + 254, viaIcmp, 3)); // mantém menor RTT (3 ms)
    assert(obs.recordHost(base + 10, viaArp));
    assert(obs.recordHost(base + 1, viaIcmp | viaArp, 2));
    assert(obs.recordHost(base + 2, viaArp));
    assert(!obs.recordHost(base + 200, viaIcmp, 0)); // ignora próprio IP
    assert(!obs.recordHost(base + 0, viaArp));       // ignora endereço de rede
    assert(!obs.recordHost(base + 255, viaArp));     // ignora broadcast
    assert(!obs.recordHost(0x0a000001u, viaArp));    // ignora outra sub-rede

    // Portas fora de ordem e duplicadas: devem ficar ordenadas e únicas.
    assert(obs.recordOpenPort(base + 1, 9100));
    assert(obs.recordOpenPort(base + 1, 80));
    assert(obs.recordOpenPort(base + 1, 631));
    assert(obs.recordOpenPort(base + 1, 80)); // duplicata ignorada na soma
    assert(!obs.recordOpenPort(base + 1, 12345)); // porta não configurada rejeitada
    assert(obs.recordOpenPort(base + 10, 22));
    assert(obs.recordOpenPort(base + 254, 80));
    assert(obs.recordOpenPort(base + 254, 53));
    obs.countTcpProbe(80);
    obs.finishScan(ScanState::complete, 5420);
    assert(!obs.recordOpenPort(base + 2, 80)); // congelado após finishScan
}

void checksScan() {
    char ipText[16];
    formatIpv4(0xc0a801fe, ipText);
    assert(std::strcmp(ipText, "192.168.1.254") == 0);

    // Sub-rede /24 padrão
    const auto s24 = planSubnet(0xc0a80164u, 0xffffff00u, 0xc0a80101u, 254);
    assert(s24.valid && !s24.truncated && !s24.gatewayOutside && s24.targetCount == 253);
    assert(s24.targetAt(0) == 0xc0a80101u);
    assert(s24.targetAt(98) == 0xc0a80163u);
    assert(s24.targetAt(99) == 0xc0a80165u);
    assert(s24.targetAt(252) == 0xc0a801feu);
    assert(s24.targetAt(253) == 0);

    // Sub-rede /30 pequena (apenas 1 vizinho utilizável)
    const auto s30 = planSubnet(0xc0a80102u, 0xfffffffcu, 0xc0a80101u, 254);
    assert(s30.valid && !s30.truncated && s30.targetCount == 1 && s30.targetAt(0) == 0xc0a80101u);

    // Sub-rede /16 ampla truncada para /24 local + gateway fora da janela
    const auto s16 = planSubnet(0x0a140532u, 0xffff0000u, 0x0a140001u, 254);
    assert(s16.valid && s16.truncated && s16.gatewayOutside && s16.targetCount == 254);
    assert(s16.targetAt(0) == 0x0a140001u);
    assert(s16.targetAt(1) == 0x0a140501u);
    assert(s16.targetAt(253) == 0x0a1405feu);

    // Limite customizado pequeno com gateway fora da janela
    const auto s10 = planSubnet(0xc0a80164u, 0xffffff00u, 0xc0a80101u, 10);
    assert(s10.valid && s10.truncated && s10.gatewayOutside && s10.targetCount == 10);
    assert(s10.targetAt(0) == 0xc0a80101u);
    for (uint32_t i = 0; i < s10.targetCount; ++i) assert(s10.targetAt(i) != 0xc0a80164u);

    const auto s1 = planSubnet(0xc0a80164u, 0xffffff00u, 0xc0a80101u, 1);
    assert(s1.valid && s1.targetCount == 1 && s1.targetAt(0) == 0xc0a80101u);

    // Entradas inválidas
    assert(!planSubnet(0x7f000001u, 0xffffff00u, 0, 254).valid); // loopback
    assert(!planSubnet(0xe0000001u, 0xffffff00u, 0, 254).valid); // multicast
    assert(!planSubnet(0xc0a80100u, 0xffffff00u, 0, 254).valid); // endereço de rede
    assert(!planSubnet(0xc0a801ffu, 0xffffff00u, 0, 254).valid); // broadcast
    assert(!planSubnet(0xc0a80101u, 0xfffffd00u, 0, 254).valid); // máscara não contígua
    assert(!planSubnet(0xc0a80101u, 0xfffffffeu, 0, 254).valid); // /31 sem faixa de broadcast
    assert(!planSubnet(0xc0a80101u, 0xffffff00u, 0, 0).valid);   // maxHosts zero

    // Normalização de portas e busca binária de serviços
    const uint16_t rawPorts[] = {8080, 0, 80, 443, 80, 22, 9100, 443};
    uint16_t norm[maxScanPorts]{};
    assert(normalizePorts(rawPorts, 8, norm) == 5);
    assert(norm[0] == 22 && norm[1] == 80 && norm[2] == 443 && norm[3] == 8080 && norm[4] == 9100);
    assert(std::strcmp(portService(22), "ssh") == 0);
    assert(std::strcmp(portService(631), "ipp") == 0);
    assert(std::strcmp(portService(9100), "jetdirect") == 0);
    assert(std::strcmp(portService(65000), "tcp") == 0);

    // Estados de varredura desativada, inválida e interrompida
    Screen screen;
    ScanConfig offCfg{};
    offCfg.enabled = false;
    Observation disabledObs(wifi);
    disabledObs.finish(End::complete, windowMs);
    assert(!disabledObs.beginScan(base + 200, 0xffffff00u, base + 254, offCfg));
    assert(scanSummary(screen, disabledObs.report()) && screen.has("inativa"));
    save("scan_disabled.json", disabledObs.report());

    Observation badNetObs(wifi);
    badNetObs.finish(End::complete, windowMs);
    assert(!badNetObs.beginScan(0, 0, 0, defaults::scan));
    assert(scanSummary(screen, badNetObs.report()) && screen.has("Sub-rede inválida"));
    save("scan_invalid.json", badNetObs.report());

    Observation partScan(wifi);
    partScan.finish(End::complete, windowMs);
    assert(partScan.beginScan(0x0a140532u, 0xffff0000u, 0x0a140001u, defaults::scan));
    partScan.countIpProbe(40);
    assert(partScan.recordHost(0x0a140001u, viaIcmp, 4));
    assert(partScan.recordOpenPort(0x0a140001u, 443));
    partScan.finishScan(ScanState::complete, 1800); // ipsProbed < targetCount => interrupted
    assert(partScan.report().scan.state == ScanState::interrupted);
    assert(scanSummary(screen, partScan.report()) && screen.has("incompleta"));
    assert(scanHostsSummary(screen, partScan.report()) && screen.has("10.20.0.1:443"));
    save("scan_interrupted.json", partScan.report());
}

void checksLink() {
    Screen screen;
    Observation quiet(wifi);
    sampleLink(quiet);
    assert(progress(screen, quiet.report(), 59) && screen.has("28/30"));
    quiet.finish(End::complete, windowMs);
    assert(quiet.report().total == 0 && quiet.report().count == 0);
    assert(linkSummary(screen, quiet.report()) && screen.has("Perda 6,7%") && screen.has("4 ms"));
    save("quiet.json", quiet.report());

    Observation timeouts(wifi);
    timeouts.startGateway(Gateway::started);
    for (unsigned i = 0; i < echoSlots; ++i) timeouts.recordEcho(i, -1);
    timeouts.finish(End::complete, windowMs);
    assert(linkSummary(screen, timeouts.report()) && screen.has("100,0%") && screen.has("Sem resposta"));
    save("timeouts.json", timeouts.report());

    Observation partial(wifi);
    partial.startGateway(Gateway::started);
    partial.recordSignal(0, 1);
    partial.recordSignal(50, -60);
    partial.recordSignal(60, -99); // segundo já amostrado
    partial.recordSignal(2000, -65);
    partial.recordSignal(windowMs, -70);
    partial.recordEcho(0, 1); // 0 ms é um RTT válido
    partial.recordEcho(0, -1);
    partial.recordEcho(1, 5);
    partial.recordEcho(2, -1);
    partial.recordEcho(3, 20);
    partial.recordEcho(4, int(echoTimeout) + 2);
    partial.recordEcho(echoSlots, 100);
    partial.finish(End::wifiLost, 9000);
    partial.recordEcho(4, 3);
    partial.recordSignal(1000, -50);
    assert(linkSummary(screen, partial.report()) && screen.has("parcial"));
    save("partial.json", partial.report());

    for (const auto status : {Gateway::absent, Gateway::failed, Gateway::started}) {
        Observation unavailable(wifi);
        unavailable.startGateway(status);
        unavailable.finish(End::complete, windowMs);
        assert(linkSummary(screen, unavailable.report()) && !screen.has("Perda"));
        save(status == Gateway::absent ? "absent.json" :
             status == Gateway::failed ? "failure.json" : "noresult.json", unavailable.report());
    }
}

int main() {
    parser();
    button();
    checksLink();
    checksScan();
    Packet a, both, b;
    a.ptr("_ipp");
    both.ptr("_IPP"); both.ptr("_airplay");
    b.ptr("_http");
    Observation sample(wifi);
    sampleLink(sample);
    assert(!fits(sample.report()));
    assert(sample.receive(a.from(1),2000));
    assert(sample.receive(both.from(1),42000));
    assert(sample.receive(b.from(2),42500));
    assert(!sample.receive(b.from(2),windowMs));
    sample.finish(End::complete,windowMs);
    assert(!sample.receive(a.from(1),45000));
    sampleScan(sample);
    const auto &r = sample.report();
    assert(r.total == 3 && r.count == 2 && r.origins[0].messages == 2 && r.origins[1].messages == 1);
    assert(r.origins[0].bytes == a.b.size()+both.b.size() && r.origins[1].bytes == b.b.size());
    assert(r.scan.hostCount == 4 && r.scan.openPortTotal == 6);
    save("aab.json",r);

    Screen screen;
    assert(scanIpProgress(screen, r.scan) && screen.has("253 / 253 IPs") && screen.has("Hosts ativos 4"));
    assert(scanPortProgress(screen, r.scan, 0) && screen.has("Portas 192.0.2.1"));
    assert(scanSummary(screen, r) && screen.has("Varredura concluída") && screen.has("Portas abertas 6"));
    assert(scanHostsSummary(screen, r) && screen.has("192.0.2.1:80,631,9100") && screen.has("192.0.2.10:22"));
    for (const auto &line : screen.lines) assert(line.size() <= 23);

    // A janela seguinte não herda anúncios nem hosts varridos de uma autorização expirada.
    assert(summary(screen, r) && screen.has("Janela concluída") && screen.has("Origens 2"));
    Consent timeout;
    assert(timeout.poll(30000, Key::released, true) == Decision::expired);
    Observation next(wifi);
    next.finish(End::complete, windowMs);
    assert(next.report().count == 0 && next.report().total == 0 && next.report().scan.hostCount == 0);
    assert(summary(screen, next.report()) && screen.has("Sem anúncios em 60 s"));
    save("after_timeout.json", next.report());

    Observation full(wifi);
    sampleLink(full);
    for (unsigned i=1; i<=64; ++i) assert(full.receive(both.from(i), i));
    assert(!full.report().unassigned);
    assert(full.receive(a.from(65),100));
    assert(full.receive(a.from(65),200));
    assert(full.receive(a.from(66),201));
    assert(full.receive(a.from(1),300));
    assert(full.receive(a.from(1),402));
    assert(progress(screen,full.report(),30) && screen.has("[#########.........]") && screen.has("64+"));
    full.finish(End::complete,60030);
    assert(summary(screen,full.report()) && screen.has("parcial"));

    // Capacidade máxima da varredura: 64 hosts ativos (todos com 20 portas abertas!) + 2 excedentes.
    assert(full.beginScan(0xac1f80fe, 0xffffff00u, 0xac1f8001, defaults::scan)); // 172.31.128.254/24
    full.countIpProbe(253);
    for (unsigned i = 64; i >= 1; --i) {
        const uint32_t hip = 0xac1f8000u + i;
        assert(full.recordHost(hip, viaIcmp | viaArp, int(i % 15)));
        for (uint8_t p = 0; p < defaults::scan.portCount; ++p)
            assert(full.recordOpenPort(hip, defaults::scan.ports[p]));
    }
    assert(!full.recordHost(0xac1f8000u + 100, viaArp));
    assert(!full.recordHost(0xac1f8000u + 101, viaIcmp, 8));
    assert(full.report().scan.hostCount == 64 && full.report().scan.extraHosts == 2);
    assert(full.report().scan.openPortTotal == 64 * 20);
    full.countTcpProbe(64 * 20);
    full.finishScan(ScanState::complete, 12450);
    assert(scanSummary(screen, full.report()) && screen.has("Ativos 64+"));
    assert(scanHostsSummary(screen, full.report()) && screen.has("+61+ hosts no JSON"));
    for (const auto &line : screen.lines) assert(line.size() <= 23);

    Report inconsistent = full.report();
    ++inconsistent.total;
    assert(!fits(inconsistent));
    Report badPorts = full.report();
    ++badPorts.scan.openPortTotal;
    assert(!fits(badPorts));
    Fake refused;
    assert(smtp(refused, example, inconsistent) == Delivery::failed && refused.out.empty());
    save("full.json",full.report());
    delivery(full.report());
    prompt(full.report());

    Observation empty(wifi);
    empty.finish(End::complete,windowMs);
    assert(summary(screen,empty.report()) && screen.has("Sem anúncios em 60 s"));
    save("empty.json",empty.report());
    Observation missing(wifi);
    missing.finish(End::noReceiver,0);
    assert(summary(screen,missing.report()) && screen.has("incompleta") && !screen.has("Origens 0"));
    save("missing.json",missing.report());
    Observation loss(wifi);
    loss.receive(a.from(2),1000);
    loss.finish(End::wifiLost,12567);
    assert(summary(screen,loss.report()) && screen.has("incompleta"));
    save("lost.json",loss.report());
    Observation beforeStart(wifi);
    beforeStart.finish(End::wifiBeforeStart,0);
    assert(!beforeStart.report().available());
    save("before.json",beforeStart.report());
    Observation interrupted(wifi);
    interrupted.finish(End::receiverLost,3000);
    save("interrupted.json",interrupted.report());
}
