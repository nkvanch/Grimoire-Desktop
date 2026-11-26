// Runs the PHONE app's real session client (src/session/peer.ts, its reducers and its TCP framing, unchanged) against a room it did not write: the native host.
// LIVE-INTEROP-001. The phone repo is only read; nothing is written to it. Started by the native tests (ui/tests/test_interop_phone_vm.cpp), which hold the room.
//
//   <phone repo>/node_modules/.bin/tsx tools/interop/phone_peers.ts '<json config>'
//
// The two sides talk over stdin/stdout, one JSON object per line: this script says what it did ({"event": ...}) and waits for {"go": ...} lines where the native
// side must act first. The final line is {"event":"final", ...} with what each phone peer ended up holding and every frame it was sent.
import path from 'node:path';
import readline from 'node:readline';
import { pathToFileURL } from 'node:url';

type Config = {
  repo: string;                       // the phone app's checkout
  host: string;
  port: number;
  scenario: 'player' | 'dm-and-player' | 'reconnect';
  marker: string;                     // text the native side hid from players; no player frame may contain it
  resumePlayer?: boolean;
};

const cfg: Config = JSON.parse(process.argv[2]);
const load = (p: string) => import(pathToFileURL(path.join(cfg.repo, p)).href);

const say = (o: unknown) => process.stdout.write(JSON.stringify(o) + '\n');
const goLines: string[] = [];
const waiting: ((l: string) => void)[] = [];
readline.createInterface({ input: process.stdin }).on('line', l => { const w = waiting.shift(); if (w) w(l); else goLines.push(l); });
const nextGo = (): Promise<string> => new Promise(res => { const l = goLines.shift(); if (l !== undefined) res(l); else waiting.push(res); });

async function until(cond: () => boolean, what: string, ms = 15000): Promise<void> {
  const start = Date.now();
  while (!cond()) {
    if (Date.now() - start > ms) throw new Error(`timeout waiting for: ${what}`);
    await new Promise(r => setTimeout(r, 25));
  }
}

async function main(): Promise<void> {
  const { SessionPeer } = await load('src/session/peer.ts');
  const { InMemoryKv } = await load('src/session/kv.ts');
  const { FakeCharacter } = await load('src/session/testing/fakeCharacter.ts');
  const { NodeClientTransport } = await load('scripts/e2e/nodeTransport.ts');

  const makePlayer = async (id: string, name: string) => {
    const kv = new InMemoryKv();
    const character = new FakeCharacter(`char_${id}`, name);
    const wire = new NodeClientTransport(cfg.host, cfg.port);
    const peer = await SessionPeer.create({ participantId: id, nickname: name, requestedCapabilities: ['player'], characterId: character.characterId, transport: wire, kv, character });
    return { peer, character, wire, kv };
  };
  const dump = (who: { peer: any; character?: any; wire: any }) => ({
    status: who.peer.status, capabilities: who.peer.capabilities, revision: who.peer.revision, lastError: who.peer.lastError,
    view: who.peer.view, results: [...who.peer.results.values()], pending: who.peer.pendingOps.length, received: who.wire.received,
    applied: who.character?.applied ?? [], hp: who.character?.hp ?? null,
  });

  if (cfg.scenario === 'player' || cfg.scenario === 'reconnect') {
    // a phone player in a room the native app hosts and the native app's DM runs
    const alice = await makePlayer('ph-alice', 'Alice');
    await alice.peer.connect();
    await until(() => alice.peer.status === 'connected', 'alice connects');
    alice.peer.announceCharacter();
    say({ event: 'joined', capabilities: alice.peer.capabilities, revision: alice.peer.revision });
    await nextGo();   // the native DM has done its part
    await until(() => alice.peer.pendingRequests().length > 0, 'alice is asked for a change');
    const req = alice.peer.pendingRequests()[0];
    say({ event: 'asked', label: req.label, changes: req.original });
    if (cfg.scenario === 'reconnect') {
      // the connection goes while a reply is on its way: the reply is kept and sent again, and applied once
      alice.peer.disconnect();
      const opId = alice.peer.respond(req.id, 'accept', {});
      await alice.peer.connect();
      await until(() => alice.peer.status === 'connected', 'alice reconnects');
      await until(() => alice.peer.resultOf(opId) !== undefined, 'the reply is answered');
    } else {
      const opId = alice.peer.respond(req.id, 'accept', {});
      await until(() => alice.peer.resultOf(opId) !== undefined, 'the reply is answered');
    }
    alice.peer.suggestRule('flanking', 'on', 'from the phone');
    // what a player may not do: the room must refuse it, whatever the phone app lets it try
    const forbidden = alice.peer.sendRaw({ kind: 'dm.end_encounter', encounterId: 'e' } as any);
    const hostOp = alice.peer.sendRaw({ kind: 'host.end_session' } as any);
    await until(() => alice.peer.resultOf(forbidden) !== undefined && alice.peer.resultOf(hostOp) !== undefined, 'the refusals arrive');
    say({ event: 'refused', dm: alice.peer.resultOf(forbidden), host: alice.peer.resultOf(hostOp) });
    await nextGo();   // the native DM has made more changes: this peer must follow them
    await new Promise(r => setTimeout(r, 400));
    say({ event: 'final', alice: dump(alice) });
    await nextGo();   // the native side has compared what the room holds with what this peer holds, before anyone leaves
    alice.peer.disconnect();
    return;
  }

  // a phone DM runs a room the native app hosts, with a phone player at the table
  const bob = await makePlayer('ph-bob', 'Bob');
  await bob.peer.connect();
  await until(() => bob.peer.status === 'connected', 'bob connects');
  bob.peer.announceCharacter();
  const dmKv = new InMemoryKv();
  const dmWire = new NodeClientTransport(cfg.host, cfg.port);
  const dm = await SessionPeer.create({ participantId: 'ph-dm', nickname: 'Phone DM', requestedCapabilities: ['dm'], transport: dmWire, kv: dmKv });
  await dm.connect();
  await until(() => dm.status === 'connected', 'the DM connects');
  say({ event: 'joined', dm: dm.capabilities, bob: bob.peer.capabilities });
  await until(() => dm.capabilities.includes('dm'), 'the DM seat is given');
  // the fight: a monster the table is told nothing of, one it is told only how hurt it is, then they change
  dm.sendRaw({ kind: 'dm.activate_encounter', encounter: { id: 'e', name: 'The vault', combatants: [{ id: 'c1', name: 'Goblin', hpState: 'healthy', ac: 12, visibility: { name: true, hpState: true, exactHp: false, ac: false, conditions: true } }] } } as any);
  await until(() => !!dm.view?.encounters?.e, 'the encounter opens');
  // a monster added mid-fight gets the campaign's default visibility (the phone's own host does the same), so the room is linked to a campaign that hides by default first
  dm.sendRaw({ kind: 'dm.select_campaign', campaignRevision: 1, policy: { campaignId: 'camp', name: 'Interop', bannedPackIds: [], bannedSubclassIds: [], requiredPacks: [], monsterHpVisibilityDefault: 'hidden' } } as any);
  await until(() => dm.view?.campaign?.campaignId === 'camp', 'the campaign is linked');
  dm.addCombatant('e', { id: 'c2', name: cfg.marker, hpState: 'healthy', ac: 17 });
  await until(() => dm.view.encounters.e.combatants.length === 2, 'the monster joins');
  dm.setCombatantVisibility('e', 'c2', { name: false, hpState: false, exactHp: false, ac: false, conditions: false });
  dm.setCombatantExactHp('e', 'c2', 47213, 99999);
  dm.setCombatantHpState('e', 'c2', 'bloodied');
  dm.setTurnOrder('e', ['c1', 'c2', 'ph-bob']);
  dm.nextTurn('e');
  const asked = dm.requestChange('ph-bob', 'Poison', [{ kind: 'hp', delta: -3 }]);
  await until(() => bob.peer.pendingRequests().length > 0, 'bob is asked');
  bob.peer.respond(bob.peer.pendingRequests()[0].id, 'accept', {});
  await until(() => dm.view.requests?.[asked.requestId]?.status === 'ACCEPTED', 'the DM sees the reply');
  dm.addSessionLog('custom_note', 'the vault is quiet');
  dm.tickRounds(1);
  await until(() => dm.pendingOps.length === 0 && bob.peer.revision === dm.revision, 'both settle', 20000);
  say({ event: 'final', dm: dump({ peer: dm, wire: dmWire }), bob: dump(bob) });
  await nextGo();
  bob.peer.disconnect();
  dm.disconnect();
}

main().then(() => process.exit(0)).catch(e => { say({ event: 'error', message: String(e && e.stack ? e.stack : e) }); process.exit(1); });
