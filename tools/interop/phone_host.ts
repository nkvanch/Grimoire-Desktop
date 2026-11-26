// Runs the PHONE app's real session host (src/session/host.ts, with its DM peer, unchanged and only read) so that THIS app's client can join it: the other direction of
// LIVE-INTEROP-001. Started by ui/tests/test_interop_phone_vm.cpp, which joins with SessionClientService and plays a player.
//
//   <phone repo>/node_modules/.bin/tsx tools/interop/phone_host.ts '<json config>'
//
// Prints one JSON object per line: {"event":"listening"}, {"event":"joined","participantId":...} once a player is in, and {"event":"final","state":...} when the player
// has done its part; then waits for {"go":...} before it stops.
import path from 'node:path';
import readline from 'node:readline';
import { pathToFileURL } from 'node:url';

type Config = { repo: string; port: number; marker: string };
const cfg: Config = JSON.parse(process.argv[2]);
const load = (p: string) => import(pathToFileURL(path.join(cfg.repo, p)).href);
const say = (o: unknown) => process.stdout.write(JSON.stringify(o) + '\n');
const goLines: string[] = [];
const waiting: ((l: string) => void)[] = [];
readline.createInterface({ input: process.stdin }).on('line', l => { const w = waiting.shift(); if (w) w(l); else goLines.push(l); });
const nextGo = (): Promise<string> => new Promise(res => { const l = goLines.shift(); if (l !== undefined) res(l); else waiting.push(res); });

async function until(cond: () => boolean, what: string, ms = 30000): Promise<void> {
  const start = Date.now();
  while (!cond()) {
    if (Date.now() - start > ms) throw new Error(`timeout waiting for: ${what}`);
    await new Promise(r => setTimeout(r, 25));
  }
}

async function main(): Promise<void> {
  const { NodeTable } = await load('scripts/e2e/table.ts');
  // this computer hosts and is the DM; the native app's client is the player
  const table = new NodeTable({ dmPolicy: 'manual', port: cfg.port, hostCaps: ['dm'] });
  await table.startHost();
  say({ event: 'listening' });
  const dm = table.hostPeer;

  const playerId = (): string | undefined => Object.values(table.state().participants as Record<string, any>).find(p => p.capabilities.includes('player'))?.id;
  await until(() => playerId() !== undefined, 'the native client joins');
  const pid = playerId() as string;
  say({ event: 'joined', participantId: pid });
  await until(() => !!(table.state().characters as any)[pid], 'the native client reports its character');

  // the fight: a monster the table is told nothing of, the room's default hiding it, then exact hit points and a turn order
  dm.sendRaw({ kind: 'dm.select_campaign', campaignRevision: 1, policy: { campaignId: 'camp', name: 'Interop', bannedPackIds: [], bannedSubclassIds: [], requiredPacks: [], monsterHpVisibilityDefault: 'hidden' } } as any);
  dm.sendRaw({ kind: 'dm.activate_encounter', encounter: { id: 'e', name: 'The vault', combatants: [{ id: 'c1', name: 'Goblin', hpState: 'healthy', ac: 12 }] } } as any);
  await until(() => !!(table.state().encounters as any).e, 'the encounter opens');
  dm.addCombatant('e', { id: 'c2', name: cfg.marker, hpState: 'healthy', ac: 17 });
  dm.setCombatantExactHp('e', 'c2', 47213, 99999);
  dm.setTurnOrder('e', ['c1', 'c2', pid]);
  dm.nextTurn('e');
  const rev = (table.state().characters as any)[pid].revision as number;
  const asked = dm.requestChange(pid, 'Poison', [{ kind: 'hp', delta: -3 }]);
  const reward = dm.grantReward(pid, 'campaign_boon', 'A Favor');
  await until(() => (table.state().requests as any)[asked.requestId]?.status === 'ACCEPTED', 'the player accepts the request', 60000);
  await until(() => (table.state().rewards as any)[reward.rewardId]?.status === 'ACCEPTED', 'the player accepts the reward', 60000);
  await until(() => Object.keys(table.state().ruleSuggestions as any).length > 0, 'the player suggests a rule', 60000);
  const suggestionId = Object.keys(table.state().ruleSuggestions as any)[0];
  dm.resolveRuleSuggestion(suggestionId, 'accept');
  await until(() => (table.state().ruleSuggestions as any)[suggestionId]?.status === 'ACCEPTED', 'the suggestion is answered');
  await until(() => (table.state().characters as any)[pid]?.persona?.enabled === true, 'the player takes on a persona', 60000);
  dm.addSessionLog('custom_note', 'the vault is quiet');
  say({ event: 'final', baseRevision: rev, requestId: asked.requestId, rewardId: reward.rewardId, suggestionId, state: table.state() });
  await nextGo();
  await table.stop();
}

main().then(() => process.exit(0)).catch(e => { say({ event: 'error', message: String(e && e.stack ? e.stack : e) }); process.exit(1); });
