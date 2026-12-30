# Echoes of Duty — Roadmap & TODO (Modalità Non-Storia stile Black Ops Cold War)

Questo file raccoglie le funzionalità ispirate alle modalità non-storia di *Call of Duty: Black Ops Cold War* **rimandate** rispetto all'implementazione Multiplayer attuale (`150 HP`, TDM / Domination / Hardpoint, Scorestreaks persistenti, Gunsmith, Mini-Map).

---

## 1. Modalità Zombies (Round-Based & Outbreak)

- [ ] **Economia di partita**
  - [ ] Valuta **Essence** per hit / kill / headshot / melee kill / riparazione barriere.
  - [ ] Drop di **Salvage** comune (verde) e raro (blu) dagli zombie.
- [ ] **Arsenal & Rarità Armi**
  - [ ] Upgrade rarità arma (`Loadout` → `Uncommon` → `Rare` → `Epic` → `Legendary`).
  - [ ] **Armor a 3 livelli** acquistabile e riparabile all'Arsenal con Salvage.
- [ ] **Pack-a-Punch, Wall Buys & Mystery Box**
  - [ ] Stazione **Pack-a-Punch** a 3 livelli (danno, caricatore, riserva munizioni).
  - [ ] **Ammo Mods** elementali (*Napalm Burst*, *Cryofreeze*, *Dead Wire*, *Brain Rot*, *Shatter Blast*).
  - [ ] **Wall Buys** e **Mystery Box** con pool armi condiviso e rarità crescente col round.
- [ ] **Perk-a-Cola (senza limite a 4 perk)**
  - [ ] *Jugger-Nog* (HP massimi e bonus armatura)
  - [ ] *Speed Cola* (ricarica e swap più veloci)
  - [ ] *Stamin-Up* (velocità di movimento e stamina sprint tattico)
  - [ ] *Quick Revive* (rigenerazione HP e revive rapido)
  - [ ] *Deadshot Daiquiri* (danno headshot / ADS snap su controller)
- [ ] **Power-Up Drop & Round Speciali**
  - [ ] Drop temporanei (*Max Ammo*, *Insta-Kill*, *Double Points*, *Nuke*, *Carpenter*).
  - [ ] Round speciali (*Hellhounds* / zombie corazzati / mini-boss a ondate periodiche).
- [ ] **Exfil (Estrazione opzionale)**
  - [ ] Disponibile dal **Round 11** e poi ogni 5 round: timer di estrazione, zona da ripulire e bonus ricompense.
- [ ] **Loadout libero** all'ingresso della partita (integrazione con Gunsmith).
- [ ] Variante **Outbreak** su mappe ampie con obiettivi rotanti e beacon warp.

---

## 2. Altre Modalità e Feature Multiplayer

- [ ] **Search & Destroy (S&D)**: round ad eliminazione senza respawn, attacco/difesa con piazzamento e disinnesco bomba sui site `A`/`B`.
- [ ] **Kill Confirmed**: drop delle piastrine (`Confirm` / `Deny`) per assegnare punti e scorestreak.
- [ ] **Free-For-All (FFA)**: tutti contro tutti senza squadre.
- [ ] **Field Upgrades**
  - [ ] *Field Mic* (ping nemici in movimento nel raggio sulla mini-mappa).
  - [ ] *Trophy System* (intercetta granate e proiettili tattici).
  - [ ] *Assault Pack / Ammo Box* (rifornimento munizioni e bonus score per squadra).
- [ ] **Wildcards & Perk Loadout**
  - [ ] *Gunfighter* (sblocca tutti gli 8 slot Gunsmith invece di 5).
  - [ ] *Perk Greed* (raddoppia gli slot perk per categoria).
- [ ] **Scorestreaks avanzati**: *Cruise Missile*, *Napalm Strike*, *Chopper Gunner*, *HARP* (ping direzionale in tempo reale).
- [ ] **Killcam & Best Play**: buffer replay eventi recenti server-side per la fine partita / morte.
- [ ] **UI Create-a-Class completa**: menu grafico Gunsmith per personalizzare ogni singolo slot invece del ciclo rapido con `G`.
- [ ] **Asset 3D e animazioni scheletriche finali**: modelli operatore/armi PBR, rig scheletrici animati collegati a `EntityAnimState` e animazioni viewmodel (ricarica tattica/vuota, ispezione, melee).
