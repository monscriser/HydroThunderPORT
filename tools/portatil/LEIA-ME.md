# Medição do Reworked no ROG Ally, no Steam Deck e em PCs com Linux

O AppImage de medição é o Reworked com um gravador. Ele grava desde o launcher: quadros, placa, processador, memória por região, espera de cada thread, downloads e preparo dos shaders. Você joga cada pista uma vez e ele anota tudo sozinho, separado por pista. Nada é enviado pela internet e as suas opções não mudam. Ele não é uma versão para distribuir.

1. Copie o AppImage de medição para o aparelho, abra e prepare o jogo pelo launcher, como sempre. O nome do arquivo tem "MEDICAO".
2. No Modo Jogo da Steam, desligue o limite de quadros da Steam e deixe a tela em 120 Hz. No launcher, deixe a geração de quadros desligada e o limite em 120 FPS.
3. Faça duas rodadas. Em cada uma, corra as mesmas pistas uma vez, em qualquer ordem, até a chegada. Quanto mais pistas, melhor; Área 51 e uma leve já servem.

   | Rodada | Resolução | Energia | Efeitos |
   |---|---|---|---|
   | 1 | 1920x1080 | 20 W | os de costume, sem mexer |
   | 2 | 1920x1080 | 25 W | Cinemático |

4. Mude os watts e os efeitos só entre uma rodada e outra, com o jogo fechado. Cada abertura cria uma pasta nova.
5. Depois de cada chegada, espere uns 12 segundos antes de apertar qualquer botão. Nesse tempo o gravador desliga um efeito de cada vez para medir quanto cada um custa, e a imagem pode mudar um pouco. É de propósito, e volta ao normal sozinho.
6. Se o jogo fechar no meio, abra de novo e faça só as pistas que faltaram.
7. Compacte a pasta `hydro-medicao`, que fica na sua pasta pessoal, e mande para o Claude. O arquivo `resumo.txt` lista as pistas que já foram gravadas.

O gravador anota sozinho a resolução, os efeitos e os limites de watts de cada corrida. Ele pesa um pouco, então o FPS real é igual ou melhor que o medido.

Para ler o resultado: `python3 tools/diag/analyze_200.py <pasta da sessão> --bins <programas da mesma build>`.

Os outros arquivos desta pasta (`medir-desempenho`, `medir-ally-*`, `diagnostico-gpu`) são das versões até a 1.3.0 e não servem para a 2.0.
