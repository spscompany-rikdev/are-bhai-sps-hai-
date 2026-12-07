import os, runpy, sys


def main():
    if len(sys.argv) >= 3 and sys.argv[1] == "--run":          # run one automation script (also used by the frozen exe)
        sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
        sys.argv = sys.argv[2:]
        runpy.run_path(sys.argv[0], run_name="__main__")
    else:
        from sps_agent.server import serve
        serve()


if __name__ == "__main__":
    main()
