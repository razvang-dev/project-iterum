# ITERUM Storage guest service

Optional Symbian 6 application, UID 0x0F172101. It uses RFs for all file operations and User::SetHomeTime for clock synchronization. The host bridge is explicitly enabled. No changes to the original firmware are required.

Build using RazvanG N-Gage SDK v1.7.0 or later from the SDK directory:
```sh
source env.sh
python3 scripts/build-project.py /path/to/Project_ITERUM_N-Gage_Once_More/guest/IterumStorage
```

Copy the contents of its build/package folder into guest/package after a successful build. The compiled application, resources, and icon are included.
