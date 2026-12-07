#!/usr/bin/env bash
# Testa horários manuais com o MPI real.
set -euo pipefail

executar() { timeout 20s mpirun --oversubscribe -np "$@"; }

sincronizou() {
    awk '/Dispersao depois:/ { ok = ($3 < 0.1) } END { exit !ok }'
}

printf '12:00:00\n' | executar 1 ./berkeley | grep -q 'Apenas um processo'
echo 'OK: 1 processo'

for n in 2 3 4 5 8 12; do
    for ((i=0; i<n; i++)); do printf '12:00:%02d\n' "$i"; done |
        executar "$n" ./berkeley | sincronizou
    echo "OK: $n processos"
done

resultado=$(printf '12:00:00\n12:00:10\n11:59:50\n13:00:00\n' | executar 4 ./berkeley)
printf '%s\n' "$resultado" | grep -q '^ 3 .*descartado'
printf '%s\n' "$resultado" | sincronizou
printf '%s\n' "$resultado" | awk '$1==1 && $5=="aceito" {ok=($6 < -9.9 && $6 > -10.1)} END {exit !ok}'
echo 'OK: escravo discrepante e ajuste esperado'

resultado=$(printf '13:00:00\n12:00:00\n12:00:10\n11:59:50\n' | executar 4 ./berkeley)
printf '%s\n' "$resultado" | grep -q '^ 0 .*descartado'
printf '%s\n' "$resultado" | sincronizou
echo 'OK: mestre discrepante corrigido'

resultado=$(printf '12:00:00\n13:00:00\n' | executar 2 ./berkeley)
printf '%s\n' "$resultado" | grep -q 'Sem maioria'
printf '%s\n' "$resultado" | awk '/Dispersao depois:/ {ok=($3 > 3599.9 && $3 < 3600.1)} END {exit !ok}'
echo 'OK: sem maioria, sem ajuste'

# Mesmo dia: horários perto da meia-noite continuam válidos.
printf '00:00:00\n00:00:10\n' | executar 2 ./berkeley | sincronizou
printf '23:59:40\n23:59:50\n' | executar 2 ./berkeley | sincronizou
echo 'OK: limites do dia'

for hora in '24:00:00' '12:60:00' '12:00:60' '1:00:00' '12:00:0x' '12:00:00x' '-1:00:00' 'abc' '' '+1:00:00' ' 1:00:00' '12:00:1:' '12:00:00 extra' '12:00:00xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx'; do
    if printf '%s\n' "$hora" | executar 2 ./berkeley >/dev/null 2>&1; then
        echo "ERRO: horario invalido aceito: $hora"
        exit 1
    else
        [[ $? == 1 ]]
    fi
done
if printf '12:00:00\n' | executar 2 ./berkeley >/dev/null 2>&1; then
    echo 'ERRO: entrada incompleta aceita'
    exit 1
else
    [[ $? == 1 ]]
fi
echo 'OK: entradas invalidas e EOF rejeitados'
printf '12:00:00\r\n12:00:10' | executar 2 ./berkeley | sincronizou
echo 'OK: CRLF e ultima linha sem quebra'
