# Local Server

Meridian 59's server, blakserv, is open source too, and running it yourself is the way to play with this client
without touching the official servers. Every release of this project comes with it as a container image:
[Meridian59/Meridian59](https://github.com/Meridian59/Meridian59)'s server, unmodified, at the same upstream commit as
the client, with its game code, strings and rooms.

```text
ghcr.io/meridian59-crossplatform/blakserv:<version>
```

`<version>` is the release's, without the `v`, and `latest` is the newest. Use the client's version: a server and a
client from the same release always fit each other. The image runs on x86_64 and arm64, with
[Docker](https://docs.docker.com/get-started/get-docker/) or anything else that runs containers.

## Starting the Server

```bash
docker run -d --name blakserv --restart unless-stopped \
  -p 127.0.0.1:5959:5959 \
  -v blakserv-savegame:/m59/savegame \
  ghcr.io/meridian59-crossplatform/blakserv:latest
```

The server listens on port 5959 of this machine only, and keeps its saved game in the `blakserv-savegame` volume. A
new game starts with one account, `meridian` with the password `meridian`, and one character slot. Stopping the
container saves the game.

| Setting                                 | What                                                                                                     |
| --------------------------------------- | -------------------------------------------------------------------------------------------------------- |
| `-e M59_ACCOUNT=…`, `-e M59_PASSWORD=…` | The first account's name and password. An empty `M59_ACCOUNT` makes none.                                |
| `-e M59_LOGINS_PER_ADDRESS=…`           | How many logins the server takes from one address. Every client coming through Docker's port shares one. |
| `-p 5959:5959`                          | Without `127.0.0.1:`, other machines on your network can connect too.                                    |

## The Server's Strings and Rooms

The client draws what the server describes, and the names, descriptions and room layouts have to be the server's own.
The image hands them out; put them in the client's resources:

```bash
docker run --rm --user "$(id -u):$(id -g)" \
  -v ~/.meridian59/resource:/out \
  ghcr.io/meridian59-crossplatform/blakserv:latest export-resources
```

This writes the server's `.rsc` and `.roo` files into `~/.meridian59/resource`, over files of the same names. Do it
again after moving to another version of the image. The game's artwork, music and sounds aren't in the image, as they
aren't in upstream's repository, and still have to come from elsewhere.

Black boxes where characters and objects should be, or `<Unknown>` for their names, mean the client's strings aren't
this server's: run the command above.

## Connecting the Client

Put this in `meridian.ini` in the [game folder](game-folder.md), with the client closed:

```ini
[Comm]
ServerNumber=101
Domain=m59-%d.localhost
SocketPort=5959
```

Then start the client and log in as `meridian` with the password `meridian`, on either server number.

The client picks its server by number, as on Windows: the login window offers 101 and 102, and these settings turn the
number into an address.

- `Domain` is the host name with `%d` where the number goes. Without `%d` the client ignores it and uses the official
  servers' names. `m59-101.localhost` and `m59-102.localhost` are both this machine: the client treats every name
  under `.localhost` as the local machine, whatever the system's own name lookup does.
- `SocketPort` is the port. Without it the port is `59` followed by the number's last two digits, 5901 for server 101.
- `ServerNumber` is the number the login window starts with.

For a server on another machine, `Domain` needs a name that resolves to it with the number in it, which a line in
`/etc/hosts` such as `192.168.1.20 m59-101` and `Domain=m59-%d` gives.

The command line can name the host and port too, as `meridian /H:<host> /P:<port>`. They last only as long as the
server number stays what `ServerNumber` says: choosing another number in the login window, or having no
`ServerNumber` at all, sends the client back to the address `Domain` gives, and without `Domain` that's an official
server. Setting `meridian.ini` as above avoids that.

On macOS the program inside the app is `/Applications/Meridian 59.app/Contents/MacOS/meridian`, and in the Flatpak it's
`flatpak run io.github.Meridian59_crossplatform.Meridian59_crossplatform`, both taking the same arguments.

## Administering the Server

The server has no window: it's administered over its maintenance port, which takes commands without a password. The
image keeps that port to itself unless you publish it, so commands go through the container:

```bash
docker exec blakserv /m59/m59server admin who
docker exec blakserv /m59/m59server admin "create automated <account> <password>" "save game"
docker logs -f blakserv
```

`create automated` makes an account with a character slot; accounts not saved with `save game` are gone if the server
doesn't get to save before it stops. `docker logs` shows the server's own logs.

> [!CAUTION]
> Never publish port 9998 beyond `127.0.0.1`. Whoever can reach the maintenance port controls the server.

To start over with a new game, remove the container and its volume:

```bash
docker rm -f blakserv && docker volume rm blakserv-savegame
```

## From a Checkout

With this repository checked out, the same server builds from `server/Dockerfile`, at the upstream commit the checkout
is at, and the tasks run it and the client together:

```bash
task server:up        # build and start the server
task run:local        # the Debug build of the client, logged in to it
task debug:local      # the same under gdb or lldb
task server:logs      # the server's logs
task server:admin -- who "show status"
task server:down      # stop it, keeping the saved game
task server:reset     # stop it and delete the saved game
```

`task run:local` plays in a game folder of its own, `.dev/home` in the checkout, so `~/.meridian59` stays as it is. Its
resources are links to the ones in `~/.meridian59/resource`, with the strings and rooms taken from the server;
`RESOURCES=<folder>` names another place to take the game's resources from:

```bash
task run:local RESOURCES=~/Games/meridian59/resource
```

`docker compose -f server/compose.yaml up -d` runs the published image the same way, and `--build` builds it instead.
[Development](development.md) has how the image follows upstream.

## Updates from the Server

A server can also send the client what changed through its update packages, which the client downloads and unpacks
into the game folder. Packages made for Windows can carry `.dll` and `.exe` files: the client keeps using its own
modules, and a package that needs Windows' updater program (`club.exe`) can't be applied, so put such updates in place
by hand.
