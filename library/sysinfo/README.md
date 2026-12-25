# sysinfo

Processes, memory, processor and disk space. macOS; Linux reads `/proc`.

```
for pid in sysinfo::tree(sysinfo::current_pid()) {
    if let Some(p) = sysinfo::process(pid) {
        println!("{} {} {}", p.pid, p.memory, p.name);
    }
}
```

## Functions

- `pids`, `processes`, `process(pid)`: parent, user, group, start time, resident memory, processor time, name.
- `tree(root)`, `exe`, `cwd`, `command_line`, `environment`, `current_pid`.
- `signal(pid, start_time, sig)`: only if it is still the same process.
- `memory()`, `cpu_ticks()` with `cpu_usage(&before, &after)`, `disk(path)`, `disks()` with path, device, kind and sizes of each mounted volume.

## Does not do

- No processor use per process as a percentage: take `cpu_ns` twice and divide.
- No network or temperatures.
- `available` space is what `df` shows; macOS can free more by deleting purgeable files.
- macOS hides memory, time and often the command line of other users' processes.

## Licence

Apache-2.0, as Clack itself.
