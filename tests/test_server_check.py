import importlib.util
import io
import json
from pathlib import Path
import unittest
from unittest.mock import patch


SCRIPT = Path(__file__).resolve().parents[1] / "tools" / "check_server.py"
SPEC = importlib.util.spec_from_file_location("check_server", SCRIPT)
check_server = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(check_server)


class Response(io.BytesIO):
    status = 200


class ServerCheckTests(unittest.TestCase):
    def test_lists_models_from_openai_compatible_response(self):
        payload = {"data": [{"id": "test-model"}, {"id": "second"}]}
        with patch.object(check_server.urllib.request, "urlopen",
                          return_value=Response(json.dumps(payload).encode())) as open_url:
            models = check_server.get_models("http://127.0.0.1:1234", 2, None)
        self.assertEqual(models, ["test-model", "second"])
        self.assertEqual(open_url.call_args.args[0].full_url,
                         "http://127.0.0.1:1234/v1/models")

    def test_chat_smoke_sends_small_non_streaming_request(self):
        response = {"choices": [{"message": {"content": "OK"}}]}
        with patch.object(check_server.urllib.request, "urlopen",
                          return_value=Response(json.dumps(response).encode())) as open_url:
            self.assertEqual(check_server.chat_smoke("http://127.0.0.1:1234", "test-model", 2, None), "OK")
        request = open_url.call_args.args[0]
        body = json.loads(request.data)
        self.assertEqual(request.full_url, "http://127.0.0.1:1234/v1/chat/completions")
        self.assertEqual(body["model"], "test-model")
        self.assertFalse(body["stream"])
        self.assertEqual(body["max_tokens"], 8)

    def test_rejects_empty_model_list(self):
        with patch.object(check_server.urllib.request, "urlopen",
                          return_value=Response(b'{"data":[]}')):
            with self.assertRaisesRegex(RuntimeError, "no model IDs"):
                check_server.get_models("http://127.0.0.1:1234", 2, None)


if __name__ == "__main__":
    unittest.main()
