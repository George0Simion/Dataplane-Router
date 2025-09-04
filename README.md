# Dataplane Router

## About 

In cadrul acestui proiect am implementat dataplane-ul unui router cu procesul de forwarding si protocoalele ARP si ICMP 

### Procesul de forwarding

Routerul primeste pachete de date pe diferite interfete si le proceseaza conform informatiilor din tabelul de rutare. Atunci cand un pachet IP ajunge la router, se verifica daca este destinat routerului sau daca trebuie sa fie redirectionat mai departe. Daca pachetul nu este destinat routerului, acesta este analizat pentru a se gasi ruta optima spre destinatia finala, pe baza unui tabel de rutare (care este organizat intr-o structura de tip trie pentru o cautare rapida). In cazul in care nu exista o ruta valida, routerul trimite un pachet ICMP de tip Destination Unreachable catre sursa pachetului.

### Protocolul ICMP

* cho Request si Echo Reply: Routerul trimite un pachet ICMP Echo Reply ca raspuns la un Echo Request primit de la o sursa. Acesta este folosit pentru verificarea conectivitatii.
* Time Exceeded (TTL Expired): Daca TTL-ul unui pachet IP ajunge la 0 sau 1, routerul trimite un pachet ICMP de tip Time Exceeded pentru a informa sursa ca pachetul nu a ajuns la destinatie din cauza expirarii timpului de viata.
* Destination Unreachable: Daca nu exista o ruta valida catre destinatia pachetului, routerul trimite un pachet ICMP Destination Unreachable.

### Protocolul ARP

* ARP Request: Daca un pachet trebuie trimis catre o destinatie care nu este in cache-ul ARP, routerul trimite un ARP Request pentru a solicita adresa MAC asociata cu o adresa IP.
* ARP Reply: Daca un router primeste un ARP Request adresat catre propriul sau IP, acesta trimite un ARP Reply cu adresa sa MAC.

### Trie

Pentru a eficientiza procesul de cautare LPM a rutei celei mai bune pentru un pachet IP, utilizam o structura de tip trie. Trie-ul este o structura de date care permite stocarea prefixelor IP pentru a face cautarile de rute foarte rapide, folosind un algoritm de cautare bazat pe biti pe fiecare nivel al trie-ului. Fiecare nod al trie-ului poate contine o intrare in tabelul de rutare (route table entry), iar atunci cand un pachet IP ajunge la router, se cauta cel mai bun prefix care se potriveste cu adresa IP de destinatie.
* Inserarea unei rute in trie: Functia trie_insert adauga o ruta in trie pe baza prefixului si a mastii.
* Cautarea unei rute in trie: Functia trie_search cauta cea mai buna ruta pentru o adresa IP data, parcurgand trie-ul pe baza bitilor adresei IP.

