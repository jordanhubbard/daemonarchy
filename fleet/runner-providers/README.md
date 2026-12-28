# Runner provider specs

Data for `farmctl fleet runner create --provider NAME`: argument-vector templates (no shell, except the one `sh -c` that backgrounds QEMU on a Mac) for create, install, ssh-info, list and delete, with
`{name} {id} {abi} {cpus} {mem_gib} {mem_mib} {disk_gb} {image} {host} {workload} {farmd_port} {ssh_port}` and the spec's own `vars`.
`farmctl fleet runner provider check FILE` renders every template and lists the commands. See docs/fleet-runners.md.
`libvirt-freebsd`, `qemu-mac-freebsd`, `bhyve-freebsd` and `jail-freebsd` are starting points that have NOT been run against real hosts yet:
check each against the host's own tooling on a throwaway instance before relying on it. `cloud.example.json` is a template only.
