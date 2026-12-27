from host_build import build_and_run

if __name__ == "__main__":
    build_and_run("acid_pattern_host_test.cpp", ["sequencer/Acid/AcidPattern.cpp"])
