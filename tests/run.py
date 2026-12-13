"""Só código local. DNS, sinal, respostas do gateway, varredura IP/TCP e SMTP são sintéticos."""
from email import policy
from email.parser import BytesParser
import ipaddress
import json
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]


def read(name):
    return json.loads(Path(name).read_text(encoding="utf-8"))


def ipv4_int(text):
    return int(ipaddress.IPv4Address(text))


def verify(folder):
    aab = read(folder / "aab.json")
    assert aab == read(root / "docs/netguard32.json")
    rows = aab["dispositivos"]
    assert [r["ipv4"] for r in rows] == ["192.0.2.1", "192.0.2.2"]
    assert [r["mensagens_validas"] for r in rows] == [2, 1]
    assert rows[0]["categorias_anunciadas"] == ["impressao", "midia"]
    assert rows[1]["categorias_anunciadas"] == []
    assert [r["bytes_mdns"] for r in rows] == [133, 48]
    assert [r["intervalo_observado_ms"] for r in rows] == [40000, 0]
    assert [r["intervalo_medio_ms"] for r in rows] == [40000, None]
    assert [r["tempo_desde_ultima_ms"] for r in rows] == [18000, 17500]
    scan = aab["varredura"]
    assert scan["estado"] == "concluida" and scan["ips_varridos"] == 253
    assert scan["hosts_ativos"] == 4 and scan["total_portas_abertas"] == 6
    assert [h["ipv4"] for h in scan["hosts"]] == [
        "192.0.2.1", "192.0.2.2", "192.0.2.10", "192.0.2.254"
    ]
    assert scan["hosts"][0]["portas_abertas"] == [80, 631, 9100]
    assert scan["hosts"][0]["servicos"] == ["http", "ipp", "jetdirect"]
    assert scan["hosts"][2]["descoberta"] == ["arp", "tcp"]
    print("OK  A, A, B + varredura /24 · 4 hosts ordenados · 6 portas TCP abertas e serviços")

    for path in folder.glob("*.json"):
        doc = read(path)
        obs, items, v = doc["observacao"], doc["dispositivos"], doc["varredura"]
        assert set(doc["wifi"]) == {"protecao", "canal", "rssi_dbm", "modo_fisico", "tempo_ate_ipv4_ms"}
        gateway = doc["diagnostico"]["gateway"]
        results = gateway["resultados"]
        if results:
            assert len(results) == gateway["tentativas_concluidas"]
            assert sum(r["rtt_ms"] is None for r in results) == gateway["sem_resposta"]
            assert gateway["respostas"] + gateway["sem_resposta"] == len(results)
        else:
            for key in ("rtt_ms", "perda_pct", "tentativas_concluidas", "respostas", "sem_resposta"):
                assert gateway[key] is None
        if obs["mensagens_validas"] is not None:
            assert len(items) == obs["origens_registradas"]
            assert obs["mensagens_validas"] == (
                sum(row["mensagens_validas"] for row in items) + obs["mensagens_sem_registro"])
        assert [item["id"] for item in items] == [f"D{i+1:03}" for i in range(len(items))]
        for item in items:
            ipaddress.IPv4Address(item["ipv4"])
        times = [item["primeira_observacao_ms"] for item in items]
        assert sorted(times) == times

        monitored = v["portas_monitoradas"]
        assert monitored == sorted(set(monitored))
        if v["estado"] in ("concluida", "parcial"):
            assert len(v["hosts"]) == v["hosts_ativos"]
            assert sum(len(h["portas_abertas"]) for h in v["hosts"]) == v["total_portas_abertas"]
            host_ips = [ipv4_int(h["ipv4"]) for h in v["hosts"]]
            assert host_ips == sorted(host_ips) and len(set(host_ips)) == len(host_ips)
            for h in v["hosts"]:
                assert h["portas_abertas"] == sorted(set(h["portas_abertas"]))
                assert set(h["portas_abertas"]).issubset(monitored)
                assert len(h["portas_abertas"]) == len(h["servicos"])
                assert h["descoberta"]
        else:
            assert v["hosts"] == [] and v["hosts_ativos"] is None and v["total_portas_abertas"] is None

    assert read(folder / "scan_disabled.json")["varredura"]["estado"] == "desativada"
    assert read(folder / "scan_invalid.json")["varredura"]["estado"] == "subrede_invalida"
    part_scan = read(folder / "scan_interrupted.json")
    assert part_scan["varredura"]["estado"] == "parcial"
    assert part_scan["varredura"]["subrede"]["truncada"] is True
    assert len(part_scan["avisos"]) == 2
    print("OK  Sub-redes /24, /30 e /16 · estados desativado, inválido e parcial · invariantes de portas")

    quiet = read(folder / "quiet.json")
    assert quiet["dispositivos"] == [] and quiet["observacao"]["mensagens_validas"] == 0
    assert quiet["diagnostico"] == aab["diagnostico"]
    signal = quiet["diagnostico"]["sinal"]
    assert signal["amostras"] == len(signal["serie_por_segundo_dbm"]) == 60
    assert signal["rssi_dbm"] == {"min": -59, "media": -57, "max": -55}
    assert signal["amplitude_db"] == 4
    gateway = quiet["diagnostico"]["gateway"]
    assert gateway["estado"] == "concluido" and gateway["respostas"] == 28
    assert gateway["perda_pct"] == 6.7 and gateway["maior_sequencia_sem_resposta"] == 2
    assert gateway["rtt_ms"] == {"min": 2, "media": 4, "max": 6}
    assert gateway["variacao_media_absoluta_ms"] == 2
    assert [d["seq"] for d in gateway["resultados"]] == list(range(1, 31))
    assert [d["seq"] for d in gateway["resultados"] if d["rtt_ms"] is None] == [9, 10]
    print("OK  Sem anúncios · 60 leituras de sinal · 28/30 respostas do gateway · 6,7% sem resposta")

    late = read(folder / "timeouts.json")["diagnostico"]["gateway"]
    assert late["respostas"] == 0 and late["perda_pct"] == 100 and late["rtt_ms"] is None
    assert late["maior_sequencia_sem_resposta"] == 30 and late["variacao_media_absoluta_ms"] is None
    partial = read(folder / "partial.json")["diagnostico"]
    assert partial["sinal"]["serie_por_segundo_dbm"] == [-60, None, -65] + [None] * 6
    assert partial["sinal"]["rssi_dbm"]["media"] == -63
    pg = partial["gateway"]
    assert pg["estado"] == "parcial" and pg["perda_pct"] == 25
    assert pg["rtt_ms"] == {"min": 0, "media": 8, "max": 19}
    assert pg["variacao_media_absoluta_ms"] == 4  # Sem comparar através de uma perda.
    for file, expected in [("absent", "sem_gateway_local"), ("failure", "falha_ao_iniciar"),
                           ("noresult", "sem_medicao"), ("missing", "nao_iniciado")]:
        assert read(folder / (file + ".json"))["diagnostico"]["gateway"]["estado"] == expected
    print("OK  RTT de 0 ms · perda total · interrupção · teste indisponível · relatório congelado")

    empty = read(folder / "empty.json")
    assert read(folder / "after_timeout.json") == empty
    print("OK  Ciclo expirado · nova janela silenciosa sem herdar registros mDNS nem hosts")
    assert empty["dispositivos"] == [] and empty["observacao"]["janela_concluida"]
    assert empty["observacao"]["mensagens_validas"] == 0 and empty["duracao_s"] == 60
    missing = read(folder / "missing.json")
    assert missing["dispositivos"] == [] and missing["duracao_s"] is None
    assert missing["diagnostico"]["sinal"]["amostras"] is None
    for k in ("origens_registradas", "mensagens_validas", "mensagens_sem_registro", "limite_excedido"):
        assert missing["observacao"][k] is None
    lost = read(folder / "lost.json")
    assert lost["duracao_s"] == 12.567 and lost["dispositivos"][0]["tempo_desde_ultima_ms"] == 11567
    interrupted = read(folder / "interrupted.json")
    assert interrupted["duracao_s"] == 3
    before = read(folder / "before.json")
    assert before["duracao_s"] is None and "Wi-Fi" in before["avisos"][0]
    for partial in (missing, lost, interrupted, before):
        assert not partial["observacao"]["janela_concluida"] and partial["avisos"]
    print("OK  Sem anúncios · receptor indisponível ou interrompido · queda do Wi-Fi")

    message = BytesParser(policy=policy.default).parsebytes((folder / "message.eml").read_bytes())
    assert not message.defects
    attachment, = message.iter_attachments()
    assert attachment.get_filename() == "netguard32.json"
    assert attachment.get_content_type() == "application/json"
    assert attachment.get_content_charset() == "utf-8"
    assert attachment["Content-Transfer-Encoding"] == "base64"
    assert max(map(len, attachment.get_payload().splitlines())) == 76
    raw = attachment.get_payload(decode=True)
    assert not attachment.defects and raw == (folder / "full.json").read_bytes()
    for hidden in ("@", "privado", "_ipp", "_airplay", "svcx9", ".local", "simulado", "a=b"):
        assert hidden not in raw.decode("utf-8").lower()
    report = json.loads(raw)
    assert report["diagnostico"] == quiet["diagnostico"]
    assert len(raw) < 65536
    obs = report["observacao"]
    assert len(report["dispositivos"]) == 64 and obs["limite_excedido"] and report["avisos"]
    assert obs["mensagens_sem_registro"] == 3 and obs["mensagens_validas"] == 69
    assert report["dispositivos"][0]["intervalo_medio_ms"] == 201
    assert all(item["categorias_anunciadas"] == ["impressao", "midia"] for item in report["dispositivos"])
    fscan = report["varredura"]
    assert fscan["hosts_ativos"] == 64 and fscan["hosts_sem_registro"] == 2
    assert fscan["limite_hosts_excedido"] is True and fscan["total_portas_abertas"] == 1280
    print(f"OK  Anexo MIME · {len(raw)} bytes UTF-8 · 64 origens mDNS + 64 hosts × 20 portas TCP")


with tempfile.TemporaryDirectory() as tmp:
    folder = Path(tmp)
    binary = folder / "test"
    sources = [f"src/{s}.cpp" for s in ("netguard", "mdns", "panel", "report", "mail")]
    subprocess.run([os.getenv("CXX", "g++"), "-std=c++17", "-Wall", "-Wextra", "-Werror",
                    "-pedantic", *shlex.split(os.getenv("CXXFLAGS", "")), "-Iinclude",
                    "tests/test.cpp", *sources, "-o", str(binary)], cwd=root, check=True)
    subprocess.run([str(binary)], cwd=folder, check=True)
    print("OK  Filtros mDNS · busca binária IP/portas · botão e display · SMTP simulado")
    verify(folder)
