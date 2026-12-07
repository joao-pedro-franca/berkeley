#!/usr/bin/env bash
# Testa horários manuais com o MPI real. A primeira linha de cada entrada é o limiar.
set -euo pipefail

executar() { timeout 20s mpirun --oversubscribe -np "$@"; }

sincronizou() {
    awk '/Dispersao depois:/ { ok = ($3 < 0.1) } END { exit !ok }'
}

printf '60\n12:00:00\n' | executar 1 ./berkeley | grep -q 'Apenas um processo'
echo 'OK: 1 processo'

for n in 2 3 4 5 8 12; do
    { echo 60; for ((i=0; i<n; i++)); do printf '12:00:%02d\n' "$i"; done; } |
        executar "$n" ./berkeley | sincronizou
    echo "OK: $n processos"
done

resultado=$(printf '60\n12:00:00\n12:00:10\n11:59:50\n13:00:00\n' | executar 4 ./berkeley)
printf '%s\n' "$resultado" | grep -q '^ 3 .*descartado'
printf '%s\n' "$resultado" | sincronizou
printf '%s\n' "$resultado" | awk '$1==1 && $5=="aceito" {ok=($6 < -9.9 && $6 > -10.1)} END {exit !ok}'
echo 'OK: escravo discrepante e ajuste esperado'

resultado=$(printf '60\n13:00:00\n12:00:00\n12:00:10\n11:59:50\n' | executar 4 ./berkeley)
printf '%s\n' "$resultado" | grep -q '^ 0 .*descartado'
printf '%s\n' "$resultado" | sincronizou
echo 'OK: mestre discrepante corrigido'

resultado=$(printf '60\n12:00:00\n13:00:00\n' | executar 2 ./berkeley)
printf '%s\n' "$resultado" | grep -q 'Sem maioria'
printf '%s\n' "$resultado" | awk '/Dispersao depois:/ {ok=($3 > 3599.9 && $3 < 3600.1)} END {exit !ok}'
echo 'OK: sem maioria, sem ajuste'

# Exercício do Arquivo 9 (X = 10 min) e exemplo do livro: limiar maior que as diferenças.
resultado=$(printf '3600\n18:00:00\n17:50:00\n18:30:00\n17:10:00\n' | executar 4 ./berkeley)
printf '%s\n' "$resultado" | awk '/Media de 4 relogios/ {ok=($NF=="s" && $(NF-1)>-450.1 && $(NF-1)<-449.9)} END {exit !ok}'
printf '%s\n' "$resultado" | sincronizou
echo 'OK: exercicio do Arquivo 9 (todos em 17:52:30)'
resultado=$(printf '3600\n03:00:00\n02:50:00\n03:25:00\n' | executar 3 ./berkeley)
printf '%s\n' "$resultado" | awk '/Media de 3 relogios/ {ok=($(NF-1)>299.9 && $(NF-1)<300.1)} END {exit !ok}'
printf '%s\n' "$resultado" | sincronizou
echo 'OK: exemplo do livro (todos em 03:05:00)'

for limiar in 0 -5 abc '60 s' nan inf '' '1e999' '60x' '60.00000000000000000000000000000000000000000000000000000000000000000000'; do
    if printf '%s\n12:00:00\n12:00:00\n' "$limiar" | executar 2 ./berkeley >/dev/null 2>&1; then
        echo "ERRO: limiar invalido aceito: $limiar"
        exit 1
    else
        [[ $? == 1 ]]
    fi
done
echo 'OK: limiares invalidos rejeitados'

# Horários perto da meia-noite, inclusive com a virada do dia.
printf '60\n00:00:00\n00:00:10\n' | executar 2 ./berkeley | sincronizou
printf '60\n23:59:40\n23:59:50\n' | executar 2 ./berkeley | sincronizou
resultado=$(printf '60\n23:59:58\n00:00:02\n23:59:59\n' | executar 3 ./berkeley)
if printf '%s\n' "$resultado" | grep -q descartado; then
    echo 'ERRO: virada da meia-noite tratada como discrepancia'
    exit 1
fi
printf '%s\n' "$resultado" | sincronizou
echo 'OK: limites do dia e passagem da meia-noite'

for hora in '24:00:00' '12:60:00' '12:00:60' '1:00:00' '12:00:0x' '12:00:00x' '-1:00:00' 'abc' '' '+1:00:00' ' 1:00:00' '12:00:1:' '12:00:00 extra' '12:00:00xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx'; do
    if printf '60\n%s\n' "$hora" | executar 2 ./berkeley >/dev/null 2>&1; then
        echo "ERRO: horario invalido aceito: $hora"
        exit 1
    else
        [[ $? == 1 ]]
    fi
done
if printf '60\n12:00:00\n' | executar 2 ./berkeley >/dev/null 2>&1; then
    echo 'ERRO: entrada incompleta aceita'
    exit 1
else
    [[ $? == 1 ]]
fi
echo 'OK: entradas invalidas e EOF rejeitados'
printf '60\n12:00:00\r\n12:00:10' | executar 2 ./berkeley | sincronizou
echo 'OK: CRLF e ultima linha sem quebra'

resultado=$(printf '60\n00:00:00\n11:59:58\n12:00:02\n12:00:00\n' | executar 4 ./berkeley)
printf '%s\n' "$resultado" | grep -q '^ 0 .*descartado'
printf '%s\n' "$resultado" | sincronizou
echo 'OK: mestre a 12 horas da maioria'
