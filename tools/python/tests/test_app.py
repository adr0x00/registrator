import unittest
from io import StringIO
from unittest.mock import patch

from registrator_tools.app import main


class MainTests(unittest.TestCase):
    def test_main_prints_ready_message(self) -> None:
        with patch("sys.stdout", new_callable=StringIO) as output:
            main()

        self.assertEqual(output.getvalue(), "Registrator Python app is ready.\n")


if __name__ == "__main__":
    unittest.main()
