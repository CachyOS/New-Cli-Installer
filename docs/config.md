# Configuring CachyOS TUI Installer

## Quick Start

1. Write a config file (see the minimal template below, or copy one from `examples/`).
2. Run the installer as root, pointing it at your config.

**Minimal headless config.** You only need to set the machine-specific fields
and the credentials; everything else has a default (see
[Running the installer](#running-the-installer) and
[Headless defaults](#headless-defaults)):
```json
{
    "install_type": "simple",
    "headless_mode": true,
    "device": "/dev/nvme0n1",
    "fs_name": "btrfs",
    "subvolumes": "default",
    "partitions": [
        {"name": "/dev/nvme0n1p1", "mountpoint": "/boot", "size": "4G", "fs_name": "vfat", "type": "boot"},
        {"name": "/dev/nvme0n1p2", "mountpoint": "/", "size": "100%", "type": "root"}
    ],
    "user_name": "user",
    "user_pass": "password",
    "root_pass": "rootpassword",
    "desktop": "kde"
}
```

## Running the installer

The installer binary is `cachyos-installer`. It must run **as root** with an
**active network connection**.

```bash
sudo cachyos-installer --config /path/to/settings.json
```

- **`--config <path>`** read the config from `<path>`. Default: `./settings.json`
  (the current directory). A config with `"headless_mode": true` installs
  unattended; otherwise the interactive TUI starts.
- **`--dry-run`** log commands instead of running them (debug builds only).
- **`--version`** print the version and exit.
- **`--help`** show usage and exit.

With no `--config` and no `settings.json` in the current directory, the
interactive TUI starts (choose Simple or Advanced with `menus`/`install_type`).

Unknown or misspelled keys are **rejected** with an error naming the offending
key, and enumerated values (`bootloader`, `fs_name`, `hw_clock`) are validated.

## Configuration Reference

| Option | Type | Default | Required (Headless) | Description |
|--------|------|---------|---------------------|-------------|
| `menus` | int | `2` | Yes* | Install type: 1=Simple, 2=Advanced (alias: `install_type`) |
| `install_type` | string | - | Yes* | `"simple"`/`"advanced"` friendlier alias for `menus` |
| `headless_mode` | bool | `false` | - | Unattended installation mode |
| `device` | string | - | Yes | Target device (e.g., `/dev/nvme0n1`) |
| `fs_name` | string | - | Yes | Root filesystem: ext4/btrfs/xfs/f2fs/zfs |
| `partitions` | array | - | Yes'1 | Partition layout (see below) |
| `partition_edits` | object | - | - | Edit the existing table instead of erasing it (see below) |
| `subvolumes` | string/array | `"default"` | - | Btrfs subvolume layout (see below) |
| `mount_opts` | string | auto | - | Custom mount options |
| `allow_auto_partition` | bool | `false` | - | **Erase `device` and auto-partition** when `partitions` is empty |
| `encrypt_swap` | bool | `false` | - | Encrypt the swap partition |
| `luks_passphrase` | string | - | - | LUKS2-encrypt the root partition |
| `zfs_passphrase` | string | - | - | Natively encrypt the zfs root pool; refused with `grub`, which cannot unlock it |
| `hostcache` | bool | `true` | - | Reuse the live env's package cache |
| `hostname` | string | `cachyos` | - | Machine hostname |
| `locale` | string | `en_US.UTF-8` | - | System locale |
| `formats_locale` | string | `locale` | - | Locale for numbers, dates and units (`LC_*` except `LC_MESSAGES`) |
| `xkbmap` | string | `us` | - | Keyboard layout (alias: `keymap`) |
| `xkb_model` | string | - | - | X11 keyboard model (e.g. `pc105`) |
| `xkb_variant` | string | - | - | Variant of the `xkbmap` layout (e.g. `nodeadkeys`) |
| `console_keymap` | string | `xkbmap` | - | vconsole keymap, when its name differs from the X11 layout (e.g. `uk` for `gb`) |
| `timezone` | string | `UTC` | - | Timezone (e.g., `America/New_York`) |
| `user_name` | string | - | Yes | Username to create (alias: `username`) |
| `user_full_name` | string | - | - | Full name stored as the account's GECOS comment |
| `user_pass` | string | - | Yes | User password, at least 4 characters (alias: `user_password`) |
| `user_shell` | string | `/usr/bin/fish` (`/bin/bash` with `server_profile`) | - | User shell path |
| `root_pass` | string | `user_pass` | - | Root password, at least 4 characters (alias: `root_password`) |
| `kernel` | string | `linux-cachyos` | - | Kernel(s) to install (space-separated); desktops also get `linux-cachyos-lts` as a fallback unless it is in `excluded_packages` |
| `desktop` | string | - | Yes'2 | Desktop environment |
| `bootloader` | string | `grub` | - | Bootloader: grub/systemd-boot/refind/limine |
| `autologin` | bool | `false` | - | Enable display-manager autologin |
| `user_groups` | array | defaults | - | Supplementary groups for the user |
| `hw_clock` | string | `utc` | - | Hardware clock: `"utc"` or `"localtime"` |
| `chwd` | bool | `true` | - | Run `chwd -a` hardware-driver profiles |
| `carry_network` | bool | `true` | - | Carry live NetworkManager connections into target |
| `os_prober` | bool | `true` | - | Let GRUB detect other installed OSes |
| `netinstall_groups` | array | - | - | Toggles on top of the `[[netinstall.group]]` defaults in `net-profiles.toml`: `"name"` checks a group, `"!name"` unchecks it |
| `additional_packages` | array | - | - | Packages installed in one transaction after the desktop/server packages |
| `excluded_packages` | array | - | - | Packages dropped from the base and desktop package lists |
| `post_install` | string | - | - | Host script run before the target is unmounted |
| `server_mode` | bool | `false` | - | Deprecated; legacy switch mapped to `server_profile` |
| `server_profile` | string | - | - | Server Edition role: `minimal`/`web`/`container-host`/`db`/`cockpit` |
| `ssh_authorized_keys` | array | - | Yes (server) | Administrator SSH public keys |
| `server_extra_packages` | array | - | - | Extra packages added on top of the profile |
| `server_extra_tcp_ports` | array | - | - | Extra firewall TCP ports opened |
| `server_extra_udp_ports` | array | - | - | Extra firewall UDP ports opened |
| `net_profiles_path` | string | - | - | User net-profiles overlay (URL or `file://` path) |

\* Exactly one of `menus` / `install_type` is required.
'1 Not required when `allow_auto_partition` is `true` or `partition_edits` is set.
'2 Not required (and must be empty) when `server_profile` is set.

### Headless defaults

In `headless_mode`, any field you leave out that has a listed default is filled
in with that default. A headless config therefore has to provide only `device`,
`fs_name`, `partitions` (unless `allow_auto_partition` or `partition_edits` is
set), `user_name` and `user_pass`. A desktop install also needs `desktop`; a
server install needs `server_profile` and `ssh_authorized_keys` instead.

---

## Install Type

### `menus`

Sets the installation type.

| Value | Meaning |
|-------|---------|
| `1` | Simple Install (automated) |
| `2` | Advanced Install (manual) |
| other | User chooses at runtime |

**Default:** `2`

```json
"menus": 1
```

---

## Install Modes

### `headless_mode`

Enable unattended installation. When `true`, all required fields must be present.

**Default:** `false`

```json
"headless_mode": true
```

### `server_mode`

**Deprecated.** Legacy switch that enabled a desktop-less install. It is now
reconciled with `server_profile`:

- `server_mode: true` with no `server_profile` → maps to the `minimal` profile.
- `server_mode: true` with a `server_profile` → uses that profile.
- `server_mode: false` combined with a `server_profile` → **error**.

Prefer `server_profile` in new configs.

```json
"server_mode": true
```

---

## Server Edition

Set `server_profile` to install headless server. Every profile builds on
a base profile that sets up SSH, ufw, and server networking, so you must
supply at least one `ssh_authorized_keys` entry.

### `server_profile`

| Value | Role |
|-|-|
| `minimal` | base only |
| `web` | Nginx |
| `container-host` | Docker compose |
| `cockpit` | Cockpit |

Profile packages, services and firewall ports come from
`server-profiles.toml` fetched fresh from upstream when reachable, otherwise
the vendored copy.

### User customization

Four keys add to the selected profile. `server_extra_packages` installs more
packages, `server_extra_tcp_ports` and `server_extra_udp_ports` open more
firewall ports, and `ssh_authorized_keys` sets the ssh keys.

### Firewall

Every server install enables **ufw**. SSH is rate-limited, and every port the
selected profile needs gets an `allow` rule. ufw already handles ICMP
and the DHCP client, so the firewall ends up default-deny inbound, leaving only
SSH and the profile's own services reachable.

### Headless example (Cockpit server)

```json
{
  "menus": 1,
  "headless_mode": true,
  "device": "/dev/nvme0n1",
  "fs_name": "ext4",
  "partitions": [
    { "name": "/dev/nvme0n1p2", "mountpoint": "/", "size": "450G", "type": "root" },
    { "name": "/dev/nvme0n1p1", "mountpoint": "/boot", "size": "512M", "fs_name": "vfat", "type": "boot" }
  ],
  "hostname": "cachyos-server",
  "locale": "en_US",
  "xkbmap": "us",
  "timezone": "Europe/Berlin",
  "user_name": "admin",
  "user_pass": "1234",
  "user_shell": "/bin/bash",
  "root_pass": "1234",
  "kernel": "linux-cachyos-server",
  "bootloader": "systemd-boot",
  "server_profile": "cockpit",
  "ssh_authorized_keys": [
    "ssh-ed25519 AAAA... admin@example.com"
  ]
}
```

---

## Device Configuration

### `device`

Target device for installation. **Warning:** This device will be wiped!

**Required in HEADLESS mode.**

```json
"device": "/dev/nvme0n1"
```

### `partitions`

Partition layout array. Each partition requires:

| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `name` | string | Yes | Device path (e.g., `/dev/sda1`) |
| `mountpoint` | string | Yes | Mount point (e.g., `/`, `/boot`) |
| `size` | string | Yes | Size (e.g., `512M`, `100G`). Use `100%` to fill the rest of the disk |
| `type` | string | Yes | `root`, `boot`, or `additional` |
| `fs_name` | string | Required for non-root | Filesystem type |

> **Note:** Root partitions inherit `fs_name` from the global setting if not specified.

```json
"partitions": [
    {"name": "/dev/nvme0n1p1", "mountpoint": "/boot", "size": "512M", "fs_name": "vfat", "type": "boot"},
    {"name": "/dev/nvme0n1p2", "mountpoint": "/", "size": "450G", "type": "root"}
]
```

### `partition_edits`

Alongside, Replace and Manual partitioning: run edits on the existing table of
`device`, then format and mount. Cannot be combined with `partitions`,
`allow_auto_partition` or the top-level `luks_passphrase`, and does not set up
a ZFS root.

Before the first edit the installer replays the whole plan against the live
table and refuses it, listing every problem, when a create leaves free space,
an op names a partition that does not exist at that point, a mounted partition
would be touched, a resize is not a shrink of ext4/ntfs above its minimum, or
the mounts lack `/` (or an ESP on UEFI) or repeat a mountpoint or device.

`ops` run in order; each one sees the table as the previous ops left it. Sizes
and offsets are bytes, `end_bytes` is inclusive.

| `op` | Required | Optional | Effect |
|-|-|-|-|
| `new_table` | `table_type` (`gpt`/`msdos`) | - | Write an empty table, **dropping every partition** |
| `create` | `start_bytes`, `end_bytes` | `fs_name`, `label`, `flags` (array) | New partition inside free space |
| `delete` | `number` | - | Remove partition `number` |
| `resize` | `number`, `end_bytes`, `size_bytes`, `fs_name` | - | Shrink the ext4/ntfs filesystem to `size_bytes`, then the partition end to `end_bytes` |
| `format` | `number`, `fs_name` | `label` | Make a new filesystem |
| `set_flag` | `number`, `flag` | `state` (default `true`) | Set a parted flag, e.g. `esp` |
| `set_label` | `number`, `fs_name`, `label` | - | Relabel the filesystem |

A shrink keeps max(1 GiB, 10%) headroom over the filesystem's minimum size
(`resize2fs -P`, `ntfsresize --info`). New partitions get the lowest unused
number, as parted assigns them, so mounts name them by that device path.

`mounts` lists what ends up in the target:

| Field | Type | Required | Description |
|-|-|-|-|
| `device` | string | Yes | Partition path once the ops ran |
| `mountpoint` | string | Yes | `/`, `/boot/efi`, `/home`, ... |
| `fs_name` | string | Required for non-root | `/` inherits the global `fs_name` and must agree with it |
| `format` | bool | - | Format before mounting (default `false`) |
| `mount_opts` | string | - | Defaults to `mount_opts`, else the filesystem's defaults |
| `esp` | bool | - | The EFI system partition; one is required on UEFI |
| `luks_passphrase` | string | - | LUKS-encrypt the partition first; needs `format` |
| `luks_mapper` | string | `/` only | Mapper name, `/` defaults to `cryptroot` |
| `luks_version` | string | - | `luks2` (default) or `luks1` |

Alongside Windows on a 512 GB disk (ESP `p1`, MSR `p2`, `C:` as `p3` from byte
122683392): shrink `C:` to 200 GiB and install into the freed space, reusing
the ESP. The new partition is `p4`:

```json
"device": "/dev/nvme0n1",
"fs_name": "btrfs",
"partition_edits": {
    "ops": [
        {"op": "resize", "number": 3, "end_bytes": 214871048191, "size_bytes": 214748364800, "fs_name": "ntfs"},
        {"op": "create", "start_bytes": 214871048192, "end_bytes": 512109142015}
    ],
    "mounts": [
        {"device": "/dev/nvme0n1p1", "mountpoint": "/boot/efi", "esp": true},
        {"device": "/dev/nvme0n1p4", "mountpoint": "/", "format": true}
    ]
}
```

See `examples/desktop-alongside.json` for a complete config.

### `fs_name`

Root filesystem type.

**Required in HEADLESS mode.**

**Valid values:** `btrfs`, `ext4`, `xfs`, `f2fs`

```json
"fs_name": "btrfs"
```

### `mount_opts`

Custom mount options. If not specified, defaults are used:

```json
"mount_opts": "compress=zstd,noatime"
```

### `subvolumes`

Btrfs subvolume layout. Only applies when root filesystem is `btrfs`.

**Default:** `"default"` (standard CachyOS layout)

**Accepted values:**

| Value | Behavior |
|-------|----------|
| `"default"` or omitted | Standard layout: `/@`, `/@home`, `/@root`, `/@srv`, `/@cache`, `/@tmp`, `/@log` |
| Array of objects | Custom subvolume definitions |

**Default layout example:**
```json
"subvolumes": "default"
```

**Custom layout example:**
```json
"subvolumes": [
    {"subvolume": "/@", "mountpoint": "/"},
    {"subvolume": "/@home", "mountpoint": "/home"},
    {"subvolume": "/@snapshots", "mountpoint": "/.snapshots"}
]
```

Each subvolume object requires:

| Field | Type | Description |
|-------|------|-------------|
| `subvolume` | string | Subvolume name (e.g., `/@home`) |
| `mountpoint` | string | Mount point in installed system (e.g., `/home`) |

---

## System Settings

### `hostname`

Machine hostname (written to `/etc/hostname`).

**Required in HEADLESS mode.** Default in interactive: `"cachyos"`

```json
"hostname": "mycomputer"
```

### `locale`

System locale. Must be valid from `/etc/locale.gen`.

**Required in HEADLESS mode.** Default in interactive: `"en_US"`

```json
"locale": "de_DE"
```

### `formats_locale`

Locale for number, date, currency and measurement formats, like Calamares'
"Numbers and dates" setting. `LANG` and `LC_MESSAGES` keep `locale`; the other
`LC_*` categories in `/etc/locale.conf` take this one, and both locales are
enabled in `/etc/locale.gen`. Must be listed in the live system's
`/etc/locale.gen`.

```json
"locale": "en_US.UTF-8",
"formats_locale": "de_DE.UTF-8"
```

### `xkbmap`

Keyboard layout for X11/Wayland.

**Required in HEADLESS mode.** Default in interactive: `"us"`

```json
"xkbmap": "de"
```

### `xkb_model`, `xkb_variant`

Optional X11 keyboard model and layout variant, written as `XkbModel` and
`XkbVariant` to `/etc/X11/xorg.conf.d/00-keyboard.conf`. Both must be listed in
the live system's `/usr/share/X11/xkb/rules/base.lst`; the variant must belong
to the `xkbmap` layout.

```json
"xkbmap": "de",
"xkb_model": "pc105",
"xkb_variant": "nodeadkeys"
```

### `timezone`

Timezone in `Zone/City` format.

**Required in HEADLESS mode.**

```json
"timezone": "Europe/Berlin"
```

---

## User Settings

### `user_name`, `user_pass`, `user_shell`

`user_name` and `user_pass` are **required in HEADLESS mode**. `user_shell`
defaults to `/usr/bin/fish` like the CachyOS Calamares installer, or
`/bin/bash` for a `server_profile`.

**Valid shells:** `/bin/bash`, `/usr/bin/zsh`, `/usr/bin/fish`

```json
"user_name": "admin",
"user_pass": "securepassword",
"user_shell": "/usr/bin/zsh"
```

### `user_full_name`

Optional full name, passed to `useradd -c`. It may not contain `:` or a line
break.

```json
"user_full_name": "Jane Doe"
```

### `root_pass`

Root password. When left out, root gets the `user_pass` password, like
Calamares' "use the same password for the administrator account" default.

```json
"root_pass": "verysecurepassword"
```

---

## Packages

### `kernel`

Kernel(s) to install. Multiple kernels can be specified separated by spaces.

**Required in HEADLESS mode.**

```json
"kernel": "linux-cachyos-bore linux-zen"
```

### `desktop`

Desktop environment to install.

**Required in HEADLESS mode.**

**Valid values:** `kde`, `gnome`, `xfce`, `sway`, `wayfire`, `i3wm`, `openbox`, `bspwm`, `lxqt`

```json
"desktop": "kde"
```

### `additional_packages`, `excluded_packages`

Pacman package names. `additional_packages` are installed in one transaction
after the desktop or server packages; `excluded_packages` are dropped from the
base and desktop package lists. A package cannot be in both.

```json
"additional_packages": ["vlc", "obs-studio"],
"excluded_packages": ["firefox"]
```

### `bootloader`

Bootloader to install.

**Required in HEADLESS mode.**

| System | Valid Values |
|--------|--------------|
| UEFI | `systemd-boot`, `grub`, `refind`, `limine` |
| BIOS | `grub` |

```json
"bootloader": "systemd-boot"
```

---

## Post-Install

### `post_install`

Path to an executable script run on the host once the install succeeded, while the target is still
mounted. The target root (e.g. `/mnt`) is passed as `$1`. A failing script is a warning.

```json
"post_install": "/root/my-setup-script.sh"
```
