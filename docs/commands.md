# Commands

What each command does, and where it differs from the one you know.  [Command packages](packages.md) says which commands
go on the disk of which machine.  All of them are in `/bin`; the source of `NAME` is `user/NAME.c`.

In the usage lines, `[ ]` means optional and `...` means one or more.  A command that takes `[FILE]` reads its standard
input when there is none, so it works after `|` and with `<`.

## The shell

`/bin/sh` runs `/etc/rc` when it starts, then reads commands from the console.

| Write | To |
| --- | --- |
| `cmd &` | run in the background |
| `cmd > FILE`, `cmd >> FILE` | write the output to a file, or add it to the end |
| `cmd < FILE` | read the input from a file |
| `a \| b \| c` | give the output of one command to the next |
| `"two words"`, `'two words'` | pass one argument with blanks in it |
| Ctrl+C | stop the command in the foreground |
| ↑ ↓ | get an earlier line back (kept in `/root/history`) |

Built in, so not in `/bin`:

| Command | What it does |
| --- | --- |
| `cd [DIR]`, `pwd` | change or show the current directory |
| `ps` | list the processes |
| `kill N` | stop process N, the number `ps` shows |
| `exit` | leave the shell; init starts a new one |

Limits:

- A line has at most 47 characters.  Longer jobs go into a script for `tzsh`, on the machines that have it.
- One line takes one `>` or one `<`, not both, and none together with a pipe.
- This shell has no wildcards, variables or `;`: `echo a ; echo b` prints `a ; echo b`.
- Two commands joined by `|` pass at most 4KB when they run at the same time; past that the shell stops them with
  `pipe: truncated at 4KB`.  With three or more commands, or too little memory, they run one after the other through a
  temporary file in the current directory, and there is no such limit.

## Files and directories

| Command | What it does |
| --- | --- |
| `ls [-l] [-h] [PATH]` | List a directory.  `-l` adds sizes, `-h` shows them in KB |
| `cat [FILE...]` | Print files |
| `cp SRC DST` | Copy one file |
| `mv SRC DST` | Rename or move |
| `rm FILE...` | Delete files |
| `unlink FILE` | Delete one file |
| `mkdir DIR`, `rmdir DIR` | Make a directory, delete an empty one |
| `touch FILE` | Make an empty file.  The time of an existing file does not change |
| `mktemp [TEMPLATE]` | Make an empty file with a new name; the `X`s at the end of the template become letters |
| `stat FILE...` | Name, type, size and blocks |
| `du [PATH]` | The size of a file, or of the files in a directory |
| `df` | Size and free space of the disk |
| `dd if=IN of=OUT [bs=N] [count=N] [skip=N] [seek=N]` | Copy blocks.  Also reads and writes the raw disks `/dev/fda` and `/dev/fdb` |
| `split [-l LINES \| -b BYTES[k]] [FILE [PREFIX]]` | Cut a file into `PREFIXaa`, `PREFIXab`, ...  The prefix has at most 6 characters |
| `basename PATH [SUFFIX]`, `dirname PATH` | The last part of a path, and what comes before it |

`dd` to a raw disk writes over the file system without asking.

## Text

| Command | What it does |
| --- | --- |
| `head [-n N] [FILE]`, `tail [-n N] [FILE]` | The first or last N lines (10).  `-5` is short for `-n 5`.  `tail` goes up to 99 |
| `grep PATTERN [FILE]` | Print the lines that contain PATTERN.  It is plain text, not a regular expression |
| `sed s/OLD/NEW/[g] [FILE]` | Replace the first OLD in each line, or all with `g`.  Plain text again; `s` is the only command |
| `sort [-n] [-r] [-f] [-u] [FILE]` | Sort lines: by number, in reverse, ignoring case, without repeats |
| `uniq [FILE]` | Drop a line that is the same as the one before |
| `wc [-l] [-w] [-c] [FILE...]` | Count lines, words and characters |
| `cut -c LIST \| -f LIST [-d C] [-s] [FILE...]` | Keep some characters or fields.  LIST looks like `1,3-5,7-` |
| `paste [-s] [-d C] FILE...` | Put up to 4 files side by side; `-` is the standard input |
| `join [-t C] FILE1 FILE2` | Join two sorted files on their first field.  A key may repeat in FILE2 only |
| `comm [-1] [-2] [-3] FILE1 FILE2` | Compare two sorted files; each option hides a column |
| `tr [-c] [-d] [-s] SET1 [SET2]` | Change, delete (`-d`) or squeeze (`-s`) characters.  Knows `a-z`, `\n`, `[:upper:]` |
| `nl [-ba] [FILE...]` | Number the lines; with `-ba` blank ones too |
| `tac [FILE...]` | Print the lines in reverse order |
| `shuf [-n COUNT] [FILE]` | Print the lines in random order |
| `fold [-s] [-w WIDTH] [FILE...]` | Break long lines, with `-s` at blanks |
| `fmt [-w WIDTH] [FILE...]` | Refill paragraphs |
| `expand [-t N] [FILE...]`, `unexpand [-a] [-t N] [FILE...]` | Tabs to spaces, and back |
| `tsort [FILE]` | Put pairs of "before after" in order |
| `tee FILE` | Copy the input to the screen and to a file |
| `echo [TEXT...]` | Print the arguments |
| `printf FORMAT [ARG...]` | Print with `%s %d %u %x %o %c %b %%`, a width, `\n` and `\t` |
| `yes [STRING...]` | Print the same line until you stop it |

## Checksums, encodings and numbers

| Command | What it does |
| --- | --- |
| `md5sum [FILE...]`, `sha1sum [FILE...]` | Hashes, printed as GNU does, so `md5sum -c` on a PC can check a copy |
| `cksum [FILE...]`, `sum [FILE...]` | The POSIX CRC and the BSD checksum |
| `base64 [-d] [-w COLS] [FILE]`, `base32 [-d] [FILE]` | Encode, or decode with `-d` |
| `od [-A n] [-v] [-b \| -c \| -x \| -t TYPE] [-N COUNT] [FILE]` | Dump a file.  TYPE is `x1`, `o1`, `d1` or `c` |
| `seq [-s SEP] [FIRST [STEP]] LAST` | Print numbers, -32768 to 32767 |
| `expr ARG...` | Calculate with 16-bit numbers or compare: `expr ( 2 + 3 ) * 4` |
| `factor NUMBER...` | Prime factors, up to 4294967295 |

The shell takes `<`, `>`, `|` and `&` for itself, so `expr` also knows the words `lt le gt ge or and`.  `*` and `(` need
no quotes.

## System

| Command | What it does |
| --- | --- |
| `date` | Date and time.  It cannot set them; `ntpdate` does |
| `uptime` | Seconds since the start.  On the Z80 it starts again from 0 after 655 seconds |
| `sleep SEC` | Wait |
| `free` | Memory blocks in use and free |
| `uname`, `hostname [NAME]` | The system; the name of the machine, or set it (kept in `/etc/hostname`) |
| `id`, `whoami`, `logname` | The user.  There is only one |
| `history` | The lines the shell remembers |
| `rsyslog MESSAGE` | Add a line to `/var/log/message`.  Quote a message with blanks |
| `rx FILE` | Receive a file over the console with XMODEM |

## vi

`vi FILE` opens or makes a file.  On the Z80 it holds about 2KB of text.

| Keys | What they do |
| --- | --- |
| `h j k l`, cursor keys | Move |
| `0 $ e` | Start of the line, end of the line, end of the word |
| `gg G 12G` | First line, last line, line 12 |
| `i a o O` | Insert before or after the cursor, or on a new line below or above.  Esc ends it |
| `x` | Delete a character |
| `dd 3dd yy p` | Delete a line, or three; copy a line; put it back |
| `u` | Undo |
| `:w :q :q! :wq :x` | Save, quit, quit without saving, save and quit |
| Ctrl+L | Draw the screen again |

## Network

How a machine reaches the network decides which commands it has:

- **`z80-z80pack` and `z80-tkboard`** have a link that carries one TCP connection.  A daemon owns it, so start `net &`
  first.  On cpmsim it is a modem that `make run` sets up on the PC.  On the board it is an ESP-WROOM-02; join the WiFi
  with `wifi` first.  If a command that you stopped with Ctrl+C left the connection up (`netstat` shows it), `kill` the
  daemon and start `net &` again.
- **`esp32-wroom-32e`** has a TCP/IP stack in its kernel and needs no daemon.  The WiFi settings are in `/etc/wifi`;
  see [its page](esp32-wroom-32e/README.md).

| Command | Z80 | ESP32 | What it does |
| --- | --- | --- | --- |
| `net &` | yes | | The daemon that owns the link |
| `wifi [SSID PASSWORD]` | board | | Join a WiFi network; with nothing, show the address.  `wifi AT+GMR` sends any AT command |
| `ifconfig` | yes | yes | Show the network interface.  It changes nothing |
| `netstat` | yes | yes | Show the TCP connection.  There is one at most |
| `route`, `arp` | | yes | Show the routes and the ARP table |
| `ping [-c COUNT] [-s SIZE] HOST` | | yes | Test whether a host answers |
| `dig` | yes | yes | Look up a name: `dig [@SERVER] NAME\|ADDRESS [TYPE] [+short]` |
| `host` | yes | yes | The same, shorter: `host [-t TYPE] NAME\|ADDRESS [SERVER]` |
| `nslookup` | yes | yes | The same again: `nslookup [-type=TYPE] NAME\|ADDRESS [SERVER]` |
| `telnet HOST PORT` | yes | yes | Talk to a TCP port |
| `nc HOST PORT`, `nc -l PORT` | | yes | The same, or wait for one connection |
| `curl [-i] [-k] [-o FILE] URL` | | yes | Fetch a page over http or https |
| `tzftp get\|put [FILE]` | yes | | Copy a file from or to `python/tzftp_srv.py` on the PC (127.0.0.1:2121) |
| `ntpdate` | yes | | Set the clock from `python/ntpdate_srv.py` on the PC, through `python/at_modem.py` |
| `mcpd [PORT]` | | yes | A server that lets an AI client drive the board; see [MCP server](esp32-wroom-32e/mcp.md) |

On the Z80 `dig`, `host` and `nslookup` know the types `A NS CNAME SOA PTR MX TXT AAAA` and ask over TCP.  They use the
server you name, then `nameserver` in `/etc/resolv.conf`, then 8.8.8.8.  On the ESP32 they take names only and return
one A record.

`atcli` and `nettest` are for testing the link itself.

## ESP32 only

| Command | What it does |
| --- | --- |
| `tzsh FILE [ARG...]`, `tzsh -c 'COMMANDS'` | Run a script: `if while until for case`, variables, `$((1 + 2))`, `&&`, `\|\|`, `test` |
| `esp32-gpio [PIN [0 \| 1 \| toggle \| in [up \| down]]]` | Read or set a pin.  `/dev/gpio/N` does it too |
| `esp32-pwm [PIN FREQ DUTY \| PIN off]` | PWM on up to 4 pins; DUTY is 0 to 100 |
| `esp32-adc [PIN [N]]` | Read an analog pin, 32 to 39; the average of N times |
| `esp32-i2c [-p SDA SCL] scan \| read ADDR REG [N] \| write ADDR BYTE...` | I2C, by default on pins 21 and 22 |
| `esp32-spi [-p SCK MOSI MISO CS] BYTE...` | SPI, by default on pins 18, 23, 19 and 5 |
| `esp32-rgb R G B [PIN]`, `esp32-rgb off` | The RGB LED of the board.  Also `red green blue yellow cyan magenta white` |

The `esp32-` commands ask the daemon `esp32d`, which `/etc/rc` starts.

## Examples

```
ls /bin | wc -l                 count the commands
sort -n n.txt | tail -3         the three largest numbers
sort -u names.txt > sorted.txt  sort into a new file
seq 5 | tac                     5 4 3 2 1, one on a line
expr 2 + 3 * 4                  14
md5sum t.txt                    compare with md5sum on the PC
yes > /dev/null &               something for ps and kill
net &                           then: dig example.com MX
```

## Not for typing

`hello a b ptx prx date_dbg cp_dbg test1 t2 blk wak calli spawn spawnc xblk ovlmain ovlsub` (Z80), and `mbtest bigbss`
(ESP32) are there for the regression tests.  `ovlsub` is a part of `ovlmain`, not a command.  On the Z80 `/bin` also holds
`driver` and `vi01` to `vi10`, parts of the kernel and of `vi`.  `hwclock` reads the clock of an MSX2 and does nothing elsewhere.
