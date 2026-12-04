"""Pass GCC a relative source input without changing the module scanner."""

import os
import sys


def main():
    command = sys.argv[1:]
    # Ninja supplies the translation unit after -c. The launcher can also
    # wrap a user-supplied launcher (for example ccache), so take the last -c.
    for index in range(len(command) - 2, 0, -1):
        if command[index] != "-c":
            continue
        source = command[index + 1]
        if os.path.isabs(source):
            command[index + 1] = os.path.relpath(source)
        break
    os.execvp(command[0], command)


if __name__ == "__main__":
    main()
