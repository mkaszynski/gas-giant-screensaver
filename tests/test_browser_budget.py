import importlib.util
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import MagicMock, patch

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('browser_budget', ROOT/'scripts/browser_budget.py')
budget = importlib.util.module_from_spec(spec)
spec.loader.exec_module(budget)


class Budget(unittest.TestCase):
    def launch(self, delegate=False, status=0, states=None, log=None, privileged=False):
        with tempfile.TemporaryDirectory() as directory:
            report = Path(directory) / 'report.json'
            command = ['browser_budget', '--report', str(report)]
            if delegate:
                command.append('--delegate-cpu')
            command += ['--', 'python3', '-c', 'pass']
            process = MagicMock()
            process.poll.return_value = status
            process.wait.return_value = status
            original = Path.read_text

            def read(path, *args, **kwargs):
                if path == Path('/proc/meminfo'):
                    return 'MemAvailable: 99999999 kB\n'
                return original(path, *args, **kwargs)

            with patch('sys.argv', command), patch.object(budget.os, 'geteuid', return_value=0 if privileged else 1000), \
                 patch.object(Path, 'read_text', read), \
                 patch.object(budget.subprocess, 'Popen', return_value=process) as launch, \
                 patch.object(budget.subprocess, 'run') as run, \
                 patch.object(budget.time, 'sleep'):
                run.return_value.stdout = 'SubState=exited\nResult=success\nExecMainCode=1\nExecMainStatus=0\n'
                if states:
                    pending = iter(states)
                    def result_for(command, **kwargs):
                        return MagicMock(stdout=next(pending) if 'show' in command else '')
                    run.side_effect = result_for
                def start(command):
                    path = Path(next(x.removeprefix('StandardOutput=append:') for x in command
                                     if x.startswith('StandardOutput=append:')))
                    # A private, non-sticky parent avoids systemd's stdout
                    # setup failure for runner-owned files in root-owned /tmp.
                    self.assertNotEqual(path.parent, Path(tempfile.gettempdir()))
                    self.assertEqual(path.stat().st_mode & 0o777, 0o600)
                    if privileged:
                        self.assertEqual(path.parent.stat().st_mode & 0o777, 0o711)
                        self.assertEqual(path.parent.stat().st_uid, os.getuid())
                    if log:
                        path.write_text(log)
                    return process
                launch.side_effect = start
                result = budget.main()
            return result, launch.call_args.args[0], json.loads(report.read_text()), launch.call_count

    def test_delegation_preserves_every_parent_resource_limit(self):
        for delegate in (False, True):
            with self.subTest(delegate=delegate):
                result, command, report, launches = self.launch(delegate)
                self.assertEqual(result, 0)
                self.assertEqual(launches, 1)
                self.assertEqual('Delegate=cpu' in command, delegate)
                for limit in ('MemoryMax=1100M', 'MemoryHigh=902M',
                              'MemorySwapMax=0', 'CPUQuota=90%',
                              'TasksMax=192', 'RuntimeMaxSec=1200', 'OOMPolicy=kill'):
                    self.assertIn(limit, command)
                self.assertEqual(report['delegate_cpu'], delegate)
                self.assertEqual(report['cpu_percent'], 90)
                self.assertEqual(report['memory_mib'], 1100)
                self.assertIn('--remain-after-exit', command)
                self.assertIn('--service-type=exec', command)
                self.assertNotIn('--wait', command)
                self.assertNotIn('--pipe', command)
                self.assertTrue(any(x.startswith('StandardOutput=append:') for x in command))

    def test_privileged_runner_log_has_a_safe_accessible_parent(self):
        with patch.dict(os.environ, {'SUDO_UID': str(os.getuid()),
                                     'SUDO_GID': str(os.getgid())}):
            result, command, _, _ = self.launch(privileged=True)
        self.assertEqual(result, 0)
        self.assertIn('--uid=' + str(os.getuid()), command)

    def test_actual_service_result_controls_success(self):
        for result, code, status, expected in (
            ('success', 1, 0, 0), ('exit-code', 1, 7, 7),
            ('signal', 2, 15, 143), ('core-dump', 3, 6, 134),
            ('oom-kill', 2, 9, 137), ('timeout', 1, 0, 1),
            ('success', 0, 0, 1),
        ):
            summary = f'Result={result}\nExecMainCode={code}\nExecMainStatus={status}\n'
            self.assertEqual(budget.command_exit(summary, 0), expected)
        self.assertEqual(budget.command_exit('', 0), 1)
        self.assertEqual(budget.command_exit('Result=success', 5), 5)

    def test_failed_delegated_launch_has_no_unbounded_retry(self):
        result, command, report, launches = self.launch(True, 1)
        self.assertEqual(result, 1)
        self.assertEqual(report['exit'], 1)
        self.assertEqual(launches, 1)
        self.assertIn('Delegate=cpu', command)

    def test_launcher_success_does_not_end_a_running_service(self):
        running = 'LoadState=loaded\nSubState=running\nExecMainCode=0\n'
        failed = 'LoadState=loaded\nSubState=failed\nResult=exit-code\nExecMainCode=1\nExecMainStatus=7\n'
        result, _, report, launches = self.launch(states=[running, running, failed])
        self.assertEqual(launches, 1)
        self.assertEqual(len(report['samples']), 3)
        self.assertEqual(report['launch_exit'], 0)
        self.assertEqual(result, 7)

    def test_disappearing_service_fails_closed(self):
        missing = 'LoadState=not-found\nSubState=dead\n'
        with patch.object(budget.time, 'monotonic', side_effect=[0, 6, 6, 6]):
            result, _, report, _ = self.launch(states=[missing, missing])
        self.assertEqual(result, 1)
        self.assertIn('disappeared', report['stopped_reason'])

    def test_monitor_itself_has_a_deadline(self):
        running = 'LoadState=loaded\nSubState=running\n'
        with patch.object(budget.time, 'monotonic', side_effect=[0, 1211, 1211]):
            result, _, report, _ = self.launch(states=[running, running])
        self.assertEqual(result, 1)
        self.assertIn('deadline', report['stopped_reason'])

    def test_child_output_is_forwarded(self):
        import contextlib
        import io
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            self.launch(log='child stdout and stderr\n')
        self.assertEqual(output.getvalue(), 'child stdout and stderr\n')

    def test_available_memory_uses_reclaimable_budget(self):
        self.assertEqual(budget.available_kib('MemFree: 2 kB\nMemAvailable: 12345 kB\nCached: 77 kB\n'),12345)

    def test_no_unsafe_fallback_when_budget_cannot_fit(self):
        with tempfile.TemporaryDirectory() as directory:
            marker = Path(directory)/'launched'
            result = subprocess.run(['python3',str(ROOT/'scripts/browser_budget.py'),'--report',directory+'/report.json',
                '--memory-mib','999999999','--','python3','-c',f'open({str(marker)!r},"w").close()'],capture_output=True,text=True)
            self.assertNotEqual(result.returncode,0)
            self.assertIn('Insufficient available memory',result.stderr)
            self.assertFalse(marker.exists())

    def test_soft_threshold_cannot_exceed_the_hard_ceiling(self):
        with tempfile.TemporaryDirectory() as directory:
            for percent in (0, 101):
                result = subprocess.run(['python3', str(ROOT/'scripts/browser_budget.py'),
                    '--report', directory+'/report.json', '--memory-high-percent', str(percent),
                    '--', 'python3', '-c', 'raise RuntimeError("must never launch")'],
                    capture_output=True, text=True)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn('between 1 and 100', result.stderr)


if __name__ == '__main__':
    unittest.main()
