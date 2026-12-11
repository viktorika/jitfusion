"""Build and check the standalone examples using the repository libraries."""

def example(name, dep, expected_output):
    """Declare an example executable and an output-checking test."""
    binary_name = name + "_example"
    native.cc_binary(
        name = binary_name,
        srcs = [name + ".cc"],
        copts = ["-Wall", "-Wextra", "-std=c++17"],
        deps = [dep],
    )
    native.sh_test(
        name = name + "_test",
        size = "small",
        srcs = ["check_output.sh"],
        args = ["$(location :%s)" % binary_name, "'%s'" % expected_output],
        data = [":" + binary_name],
    )
