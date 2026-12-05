import 'jasmine';
import fs from 'fs';
import os from 'os';
import path from 'path';
import { Architecture, PLATFORM } from '../core/constants';
import { bazelrcDefinesConfig } from './BazelClient';
import { resolveBazelBuildArgs } from './applicationUtils';

describe('per-platform bazel configs', () => {
  let projectDir: string;
  let originalCwd: string;

  const writeProject = (bazelrc: string | undefined) => {
    fs.writeFileSync(path.join(projectDir, 'MODULE.bazel'), '');
    if (bazelrc !== undefined) {
      fs.writeFileSync(path.join(projectDir, '.bazelrc'), bazelrc);
    }
  };

  beforeEach(() => {
    originalCwd = process.cwd();
    projectDir = fs.realpathSync(fs.mkdtempSync(path.join(os.tmpdir(), 'valdi-configs-')));
    process.chdir(projectDir);
  });

  afterEach(() => {
    process.chdir(originalCwd);
    fs.rmSync(projectDir, { recursive: true, force: true });
  });

  it('detects a defined config but not one that only shares a prefix', () => {
    writeProject('build:android_toolchains --extra_toolchains=@androidndk//:all\n');
    expect(bazelrcDefinesConfig('android')).toBeFalse();
    expect(bazelrcDefinesConfig('android_toolchains')).toBeTrue();
  });

  it('ignores a commented-out config', () => {
    writeProject('# build:ios --foo\n');
    expect(bazelrcDefinesConfig('ios')).toBeFalse();
  });

  it('passes --config=ios and --config=android only when the project defines them', () => {
    writeProject('build:ios --@valdi//bzl/valdi:target_platforms=ios\nbuild:android --config=android_toolchains\n');
    const ios = resolveBazelBuildArgs(PLATFORM.IOS, 'debug', [], false, false, false, undefined);
    const android = resolveBazelBuildArgs(PLATFORM.ANDROID, 'debug', [Architecture.ARM64], false, false, false, undefined);
    expect(ios).toContain('--config=ios');
    expect(ios).not.toContain('--config=android');
    expect(android).toContain('--config=android');
    expect(android).not.toContain('--config=ios');
  });

  it('leaves projects bootstrapped by an older CLI unchanged', () => {
    writeProject('common --enable_platform_specific_config\n');
    expect(resolveBazelBuildArgs(PLATFORM.IOS, 'debug', [], false, false, false, undefined)).not.toContain('--config=');
    expect(resolveBazelBuildArgs(PLATFORM.ANDROID, 'debug', [Architecture.ARM64], false, false, false, undefined)).not.toContain('--config=');
  });
});
