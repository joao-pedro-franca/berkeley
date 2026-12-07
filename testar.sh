#!/usr/bin/env bash
# Executa o programa em vários cenários e confere os resultados.
set -euo pipefail

executar() { mpirun --oversubscribe -np "$@"; }

# Confere se a dispersão final ficou abaixo de 0,1 s.
sincronizou() {
    executar "$@" | awk '/Dispersao depois:/ { ok = ($3 < 0.1) } END { exit !ok }'
}

executar 1 ./berkeley | grep -q 'Apenas um processo'
echo 'OK: 1 processo'

for n in 2 3 4 5 8 12; do
    sincronizou "$n" ./berkeley
    echo "OK: $n processos"
done

executar 4 ./berkeley 3 | grep -q '^ 3 .*descartado'
sincronizou 4 ./berkeley 3
echo 'OK: escravo defeituoso descartado e corrigido'

executar 4 ./berkeley 0 | grep -q '^ 0 .*descartado'
sincronizou 4 ./berkeley 0
echo 'OK: mestre defeituoso descartado e corrigido'

executar 2 ./berkeley 1 | grep -q 'Sem maioria'
echo 'OK: dois relogios distantes, nenhum ajuste'

for arg in abc -1 4; do
    if executar 4 ./berkeley "$arg" >/dev/null 2>&1; then
        echo "ERRO: argumento invalido aceito: $arg"
        exit 1
    fi
done
echo 'OK: argumentos invalidos rejeitados'
