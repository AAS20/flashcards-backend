const container = document.getElementById('swagger-ui');

if (typeof SwaggerUIBundle === 'function') {
  SwaggerUIBundle({
    domNode: container,
    url: './openapi.yaml',
    deepLinking: true,
    docExpansion: 'list',
    validatorUrl: null,
    presets: [SwaggerUIBundle.presets.apis],
  });
} else {
  const link = document.createElement('a');
  link.href = './openapi.yaml';
  link.textContent = 'Открыть описание API в формате OpenAPI 3.1';
  container.append('Swagger UI не загрузился. ', link);
}
