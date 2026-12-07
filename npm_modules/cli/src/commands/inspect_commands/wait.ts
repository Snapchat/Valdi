import type { Argv } from 'yargs';
import { CliError } from '../../core/errors';
import type { ArgumentsResolver } from '../../utils/ArgumentsResolver';
import { DEFAULT_PORT, connectToDaemon, resolveClientId } from '../../utils/daemonClient';
import type { RemoteContext } from '../../utils/daemonClient';
import { makeCommandHandler } from '../../utils/errorUtils';

interface CommandParameters {
  contextId: string | undefined;
  port: number;
  client: string | undefined;
  rootComponent: string | undefined;
  tag: string | undefined;
  key: string | undefined;
  accessibilityId: string | undefined;
  text: string | undefined;
  gone: boolean;
  timeoutMs: number;
  intervalMs: number;
  pretty: boolean;
}

export interface WaitCriteria {
  rootComponent?: string | undefined;
  tag?: string | undefined;
  key?: string | undefined;
  accessibilityId?: string | undefined;
  text?: string | undefined;
}

export interface WaitMatch {
  contextId: string;
  rootComponentName: string;
  elementId?: number | undefined;
  tag?: string | undefined;
  key?: string | undefined;
}

export interface WaitResult {
  matched: boolean;
  gone: boolean;
  elapsedMs: number;
  polls: number;
  criteria: WaitCriteria;
  match?: WaitMatch | undefined;
}

interface RenderedNode {
  tag?: string;
  key?: string;
  element?: { id?: number; attributes?: Record<string, unknown> };
  children?: RenderedNode[];
}

export function hasNodeCriteria(criteria: WaitCriteria): boolean {
  return (
    criteria.tag !== undefined ||
    criteria.key !== undefined ||
    criteria.accessibilityId !== undefined ||
    criteria.text !== undefined
  );
}

export function nodeMatches(node: RenderedNode, criteria: WaitCriteria): boolean {
  if (criteria.tag !== undefined && node.tag !== criteria.tag) return false;
  if (criteria.key !== undefined && node.key !== criteria.key) return false;
  const attributes = node.element?.attributes;
  if (criteria.accessibilityId !== undefined && attributes?.['accessibilityId'] !== criteria.accessibilityId)
    return false;
  if (criteria.text !== undefined) {
    const value = attributes?.['value'];
    if (typeof value !== 'string' || !value.includes(criteria.text)) return false;
  }
  return true;
}

export function findNode(tree: unknown, criteria: WaitCriteria): RenderedNode | undefined {
  const roots: unknown[] = Array.isArray(tree) ? (tree as unknown[]) : [tree];
  const stack = roots.slice().reverse();
  while (stack.length > 0) {
    const node = stack.pop();
    if (node === null || typeof node !== 'object') continue;
    const rendered = node as RenderedNode;
    if (nodeMatches(rendered, criteria)) return rendered;
    if (Array.isArray(rendered.children)) {
      for (let i = rendered.children.length - 1; i >= 0; i--) stack.push(rendered.children[i]);
    }
  }
  return undefined;
}

export interface Probe {
  listContexts(): Promise<RemoteContext[]>;
  getTree(contextId: string): Promise<unknown>;
}

// The runtime rejects a tree request for a context that unmounted since it was listed, or has not rendered yet.
function isContextUnavailableError(error: unknown): boolean {
  return (
    error instanceof Error && (error.message.startsWith('No context with id ') || error.message === 'No root node')
  );
}

export async function findMatch(
  probe: Probe,
  criteria: WaitCriteria,
  contextId?: string,
): Promise<WaitMatch | undefined> {
  const allContexts = await probe.listContexts();
  const contexts = allContexts.filter(
    context =>
      (contextId === undefined || context.id === contextId) &&
      (criteria.rootComponent === undefined || context.rootComponentName === criteria.rootComponent),
  );
  for (const context of contexts) {
    if (!hasNodeCriteria(criteria)) {
      return { contextId: context.id, rootComponentName: context.rootComponentName };
    }
    let contextTree: unknown;
    try {
      contextTree = await probe.getTree(context.id);
    } catch (error) {
      if (isContextUnavailableError(error)) continue;
      throw error;
    }
    const node = findNode(contextTree, criteria);
    if (node) {
      return {
        contextId: context.id,
        rootComponentName: context.rootComponentName,
        elementId: node.element?.id,
        tag: node.tag,
        key: node.key,
      };
    }
  }
  return undefined;
}

export interface WaitOptions {
  gone: boolean;
  timeoutMs: number;
  intervalMs: number;
  now?: () => number;
  sleep?: (ms: number) => Promise<void>;
}

export async function waitFor(
  check: () => Promise<WaitMatch | undefined>,
  criteria: WaitCriteria,
  options: WaitOptions,
): Promise<WaitResult> {
  const now = options.now ?? Date.now;
  const sleep = options.sleep ?? ((ms: number) => new Promise<void>(resolve => setTimeout(resolve, ms)));
  const start = now();
  let polls = 0;
  for (;;) {
    polls++;
    const match = await check();
    const satisfied = options.gone ? match === undefined : match !== undefined;
    const elapsedMs = now() - start;
    if (satisfied) {
      return { matched: true, gone: options.gone, elapsedMs, polls, criteria, match };
    }
    if (elapsedMs + options.intervalMs > options.timeoutMs) {
      return { matched: false, gone: options.gone, elapsedMs, polls, criteria, match };
    }
    await sleep(options.intervalMs);
  }
}

export function validateWaitArguments(criteria: WaitCriteria, timeoutMs: number, intervalMs: number): void {
  if (criteria.rootComponent === undefined && !hasNodeCriteria(criteria)) {
    throw new CliError('Pass at least one of --root-component, --tag, --key, --accessibility-id or --text.');
  }
  if (!Number.isFinite(timeoutMs) || timeoutMs <= 0) {
    throw new CliError('--timeout-ms must be a positive number.');
  }
  if (!Number.isFinite(intervalMs) || intervalMs <= 0) {
    throw new CliError('--interval-ms must be a positive number.');
  }
}

async function inspectWait(argv: ArgumentsResolver<CommandParameters>) {
  const contextId = argv.getArgument('contextId');
  const port = argv.getArgument('port');
  const clientOverride = argv.getArgument('client');
  const criteria: WaitCriteria = {
    rootComponent: argv.getArgument('rootComponent'),
    tag: argv.getArgument('tag'),
    key: argv.getArgument('key'),
    accessibilityId: argv.getArgument('accessibilityId'),
    text: argv.getArgument('text'),
  };
  const gone = argv.getArgument('gone');
  const timeoutMs = argv.getArgument('timeoutMs');
  const intervalMs = argv.getArgument('intervalMs');
  const pretty = argv.getArgument('pretty');

  validateWaitArguments(criteria, timeoutMs, intervalMs);

  const conn = await connectToDaemon(port);
  try {
    await conn.configure();
    const clientId = await resolveClientId(conn, clientOverride);
    const probe: Probe = {
      listContexts: () => conn.listContexts(clientId),
      getTree: id => conn.getContextTree(clientId, id, false),
    };
    const result = await waitFor(() => findMatch(probe, criteria, contextId), criteria, {
      gone,
      timeoutMs,
      intervalMs,
    });
    console.log(pretty ? JSON.stringify(result, null, 2) : JSON.stringify(result));
    if (!result.matched) {
      process.exitCode = 1;
    }
  } finally {
    conn.close();
  }
}

export const command = 'wait [contextId]';
export const describe =
  'Wait until a context, element or text appears (or, with --gone, disappears) in a running app. Exits 1 on timeout.';
export const builder = (yargs: Argv<CommandParameters>) => {
  yargs
    .positional('contextId', {
      describe: 'Only look in this context (default: all contexts)',
      type: 'string',
    })
    .option('port', {
      describe: 'Daemon TCP port (use 13591 for standalone macOS apps)',
      type: 'number',
      default: DEFAULT_PORT,
    })
    .option('client', {
      describe: 'Client ID to target (from "valdi inspect devices")',
      type: 'string',
    })
    .option('root-component', {
      describe: 'Match a context whose root component has this name',
      type: 'string',
    })
    .option('tag', {
      describe: 'Match a node with this tag (element type or component name)',
      type: 'string',
    })
    .option('key', {
      describe: 'Match a node with this key',
      type: 'string',
    })
    .option('accessibility-id', {
      describe: 'Match a node with this accessibilityId attribute',
      type: 'string',
    })
    .option('text', {
      describe: 'Match a node whose value attribute contains this text',
      type: 'string',
    })
    .option('gone', {
      describe: 'Wait for the match to disappear instead of appear',
      type: 'boolean',
      default: false,
    })
    .option('timeout-ms', {
      describe: 'Give up after this many milliseconds',
      type: 'number',
      default: 10_000,
    })
    .option('interval-ms', {
      describe: 'Time between polls in milliseconds',
      type: 'number',
      default: 250,
    })
    .option('pretty', {
      describe: 'Pretty-print JSON output',
      type: 'boolean',
      default: false,
    });
};
export const handler = makeCommandHandler(inspectWait);
