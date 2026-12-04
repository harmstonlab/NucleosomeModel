#!/bin/sh
#
# Prints the short name of the OS that goes in the program's name. This is the same
# as os_tag() in ../standalone/build.sh, which names the packaged Perl version.
# RHEL, Rocky, AlmaLinux etc. give el<major version> (e.g. el10). Anything else gives
# the ID and version from /etc/os-release (e.g. ubuntu24.04).

[ -r /etc/os-release ] || { echo linux; exit 0; }
(
   . /etc/os-release
   version=${VERSION_ID:-}
   case " ${ID:-} ${ID_LIKE:-} " in
      *" rhel "*) echo "el${version%%.*}" ;;
      *)          echo "${ID:-linux}$version" ;;
   esac
) | tr -cd 'A-Za-z0-9._-'
