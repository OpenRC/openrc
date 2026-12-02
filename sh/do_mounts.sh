#!/bin/sh -ex

root=$(mktemp -d) # openrc-root.XXXXXXXXXX)
eerror() { printf "%s\n" "$*"; }

for mount; do
	case $mount in
	#@system|@system:*) shift; set -- "$@" /boot:r /etc:r ;;
	/*|tmpfs:/*) ;; # shift; set -- "$@" "$mount" ;;
	#@*:*) eerror "unknown mount set $mount"; exit 1 ;;
	"--") ;;
	*) eerror "invalid mount spec $mount"; exit 1 ;;
	esac
done

apply_mount() {
	local IFS src=$1 dst= flags=

	case $src in
	tmpfs)
		dst=$2 flags=$3
		set -- -t tmpfs
		mkdir -p "$root$dst"
		;;
	*)
		case $# in
		3) dst=$2 flags=$3 ;;
		1|2) dst=$1 flags=$2 ;;
		*) IFS=:; eerror "invalid mount spec $*"; return 1 ;;
		esac
		set -- --bind

		if [ -d "$src" ]; then
			mkdir -p "$root$dst"
		else
			mkdir -p "$root${dst%/*}"
			touch "$root$dst"
		fi

		;;
	esac

	mount "$@" ${flags:+-o "$flags"} "$src" "$root$dst"
}

#IFS=$'\n'
#set -- $(printf '%s\n' "$@" | sort)

mount --bind / "$root"

IFS=': '
for mount; do
	[ "$mount" = "--" ] && { shift; break; }
	apply_mount $mount
	shift
done

cd "$root"
pivot_root . .
exec "$@"
