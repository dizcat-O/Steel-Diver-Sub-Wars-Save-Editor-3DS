# Steel Diver: Sub Wars - save file format (decompiled from update v5.5.0 code, EU)

Source: natives `sysSaveDataSave` (0x349500), `sysSaveDataLoad` (0x349130), `sysSaveDataClear` (0x348E3C),
`SaveData::read` (0x30E728), `SaveData::write` (0x17E974), CRC (0x2550A4). Not yet checked against a real save dump.

## Where
- Save archive is mounted as `data:`; the game reads/writes one file: `data:/save` (script call: `sysSaveDataSave("save", 27)`).
- The first argument is both the file name AND a key-name prefix filter: only globals whose name starts with `save` are written.
- The second argument (27) is the save version. On load the file's version must equal the version the script asks for, otherwise load fails.

## File layout (little endian)
```
u32  crc32          CRC32 (poly 0xEDB88320, init 0xFFFFFFFF, final xor 0xFFFFFFFF = zlib crc32) of everything after this field
u32  version        27
u32  nInts
u32  nArrays
nInts   x { char name[]\0 ; i32 value }
nArrays x { char name[]\0 ; u32 count ; i32 data[count] }
```
Names are NUL terminated, max 1023 chars. Load applies each int with `sysSetGlobal(name, v)` and each array with `sysSetGlobalArray(name, data, count)`.
A bad checksum rejects the file (the game then formats / treats the save as corrupt), so any editor MUST recompute the CRC.

## Known keys (from the Pawn scripts, `%d` = index)
- Subs: `save.sub.unlock` / `save.sub.unlock2` / `save.sub.owned` / `save.p3.sub.unlock` / `save.p3.sub.owned`, `save.sub.typenum`, `save.sub.typenum2`,
  `save.sub.type%d.{pattern,games,wins,unlockdays,expanded,crew%d}`, `save.p3.sub.type%d.crew%d`
- Paint: `save.sub.pattern.unlock`, `save.sub.pattern.new`, `save.sub.pattern%d.color{0,1,2}`
- Crew: `save.sub.crew.unlock` (32 cells), `save.p3.sub.crew.unlock` (8 cells), `save.sub.crew.new`, `save.p3.sub.crew.new`, `save.sub.crew.{games,local.games,single.games}.%d`
- Single player: `save.single.s%d.l%d.{1sttry,playcount,medal%ds}`, `save.single.stage%d.level%d.time`, `save.single.playcount`, `save.single.sessionplaycount`
- Multi totals: `save.multi.{games,gamesv3,wins,losses,ties,quits,kills,killed,hits,shots,allyhits,distance,points,topconsec,topconsecsub,isguest,numcards,cardsort,...}`
- Multi cards (friend cards, `%03d`): `save.multi.card%03d.{id,pid,mii,sub,team,games,wins,losses,ties,quits,kills,killed,hits,shots,allyhits,distance,points,topconsec,block,favorite,isguest,year,month,day,hour,minute}`
- Battle records: `save.multi.battlerecord.{count,index,%d.{points,team,teamwon,consecwins,year,month,day,hour,minute}}`
- Stage counters: `save.multi.stage%d.games`, `save.multi.local.stage%d.games`, `save.multi.friend.stage%d.games`
- Options / misc: `save.sub.{gyroenabled,yinverted,extraenabled,morsechatdisable,playreportenable,filteredname,enlist,erasecount,ghosttype}`,
  `save.sub.play.{time,count,datefirst,datelast,span,interval}`, `save.sub.shop.*`, `save.sub.sale.*`, `save.sub.trialshop*`
