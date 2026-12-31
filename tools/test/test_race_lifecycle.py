import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

from race_lifecycle import Session, identify, read_replay


class LifecycleTests(unittest.TestCase):
    def test_result_requires_scoreboard_columns(self):
        self.assertEqual(identify("RESULTADO DA CORRIDA\nPILOTO BARCO CHEGADA"), "result")
        self.assertEqual(identify("RACE RESULT\nDRIVER BOAT BEST LAP"), "result")
        self.assertEqual(identify("RESULTADO DA CORRIDA\nCONTINUAR"), "unknown")
        self.assertEqual(identify("Tempo 0:02\nPosição 16/16\nFINISH"), "unknown")

    def test_pause_quit_and_menu_are_distinct(self):
        pause = "PAUSA\nRetomar Jogo\nSair do Evento\n"
        self.assertEqual(identify(pause), "pause")
        self.assertEqual(identify(pause + "Você não recebe créditos pelo evento."), "quit_selected")
        self.assertEqual(identify("Tem certeza de que quer sair da partida?\nSIM NÃO"),
                         "quit_confirmation")
        self.assertEqual(identify("Tem certeza de que quer sair do jogo? Todo o\n"
                                  "progresso não salvo será perdido."),
                         "quit_confirmation")
        self.assertEqual(identify("MENU PRINCIPAL\nJogador Individual\nMultijogador"), "menu")
        self.assertEqual(identify("Corrida\nMestre dos Anéis\nDesafio"), "single_player_menu")
        self.assertEqual(identify("PAUSA\nVoltar ao Menu Principal"), "unknown")

    def test_replay_rejects_invalid_input(self):
        with tempfile.TemporaryDirectory() as temp:
            route = Path(temp) / "drive.csv"
            route.write_text("ms,buttons,throttle,steering\n100,0,255,1000\n200,0,0,0\n")
            self.assertEqual(read_replay(route), [(100, 0, 255, 1000), (200, 0, 0, 0)])
            for event in ("99,0,255,0", "200,0,256,0", "200,65536,0,0"):
                route.write_text(f"ms,buttons,throttle,steering\n100,0,0,0\n{event}\n")
                with self.assertRaises(ValueError):
                    read_replay(route)

    def test_return_requires_a_game_menu(self):
        session = Session(SimpleNamespace(sandbox=Path("."), mode="finish"))
        with (patch.object(session, "press") as press,
              patch.object(session, "observe", return_value=("menu", "MENU PRINCIPAL")) as observe,
              patch.object(session, "record") as record):
            session.return_from_result("RACE RESULT\nDRIVER BOAT\nCONTINUE")
            press.assert_called_once_with(4096)
            observe.assert_called_once()
            record.assert_called_once_with("menu", "MENU PRINCIPAL")
        with self.assertRaisesRegex(RuntimeError, "ação de retorno"):
            session.return_from_result("RACE RESULT\nDRIVER BOAT")

    def test_no_result_fails_on_deadline(self):
        args = SimpleNamespace(sandbox=Path("."), mode="finish", timeout=0.06)
        session = Session(args)
        with (patch.object(session, "check_process"),
              patch.object(session, "observe", return_value=("unknown", "Tempo 0:02")),
              patch.object(session, "pad")):
            with self.assertRaisesRegex(RuntimeError, "Tempo esgotado"):
                session.finish([(0, 0, 255, 0)])


if __name__ == "__main__":
    unittest.main()
