#!/bin/bash

declare -A syncMap
declare -A statusMap
declare -A timeMap

# command line arguments
while getopts ":p:c:" opt; do
  case $opt in
    p)
      path="$OPTARG"
      ;;
    c)
      command="$OPTARG"
      ;;
    \?)
      echo "Not available choice: -$OPTARG" >&2
      exit 1
      ;;
    :)
      echo "The choice -$OPTARG needs an argument." >&2
      exit 1
      ;;
  esac
done

if [ -z "$path" ]; then
  echo "You need to give a path with the -p"
  exit 1
fi


# RURGE COMMAND #
if [ "$command" == "purge" ]; then
  # Check if path is in the list of sources
  if grep -Fxq "$path" /home/users/sdi2000059/Programs/SYSPRO/fss_sources.txt; then
    echo "ATTENTION $path is a source directory. Purge not allowed."
    exit 1
  fi

  if [ -d "$path" ]; then
    echo "Deleting directory $path..."
    rm -rf "$path"
    echo "Purge complete."
  elif [ -f "$path" ]; then
    echo "Deleting file $path..."
    rm -f "$path"
    echo "Purge complete."
  else
    echo "Logfile/Directory is not correct."
    exit 1
  fi

# Other commands #
elif [ "$command" == "listAll" ]; then
  echo "ListAll command not available right now."

elif [ "$command" == "listMonitored" ]; then
  echo "ListMonitored command not available right now."

elif [ "$command" == "listStopped" ]; then
  echo "ListStopped command not available right now."

else
  echo "Uknown command: $command"
  exit 1
fi