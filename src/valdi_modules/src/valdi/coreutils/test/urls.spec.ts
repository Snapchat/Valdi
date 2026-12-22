import * as urls from 'coreutils/src/url';
import 'jasmine/src/jasmine';

describe('coreutils > url', () => {
  it('should encode query params', () => {
    expect(urls.encodeQueryParams({})).toEqual('');
    expect(urls.encodeQueryParams({ foo: 'bar' })).toEqual('foo=bar');
    expect(urls.encodeQueryParams({ foo: 'bar bar' })).toEqual('foo=bar%20bar');
    expect(urls.encodeQueryParams({ foo: 'bar', bar: 'baz' })).toEqual('foo=bar&bar=baz');
    expect(urls.encodeQueryParams({ foo: undefined })).toEqual('');
    expect(urls.encodeQueryParams({ foo: 200 })).toEqual('foo=200');
    expect(urls.encodeQueryParams({ 'foo bar': 'baz' })).toEqual('foo%20bar=baz');
  });

  it('should decode query params', () => {
    expect(urls.decodeQueryParams('')).toEqual({});
    expect(urls.decodeQueryParams('foo=bar')).toEqual({ foo: 'bar' });
    expect(urls.decodeQueryParams('foo=bar%20bar')).toEqual({ foo: 'bar bar' });
    expect(urls.decodeQueryParams('foo=bar&bar=baz')).toEqual({ foo: 'bar', bar: 'baz' });
    expect(urls.decodeQueryParams('foo=200')).toEqual({ foo: '200' });
    expect(urls.decodeQueryParams('foo=bar&foo=baz')).toEqual({ foo: 'baz' });
  });

  it('should keep equals signs in query param values', () => {
    expect(urls.decodeQueryParams('token=YWJjZA==')).toEqual({ token: 'YWJjZA==' });
    expect(urls.decodeQueryParams('foo=a=b&bar=baz')).toEqual({ foo: 'a=b', bar: 'baz' });
    expect(urls.decodeQueryParams('foo=')).toEqual({ foo: '' });
    expect(urls.decodeQueryParams('foo')).toEqual({ foo: undefined });
  });

  it('should create a url with params', () => {
    expect(urls.pathWithParams('', { foo: 'bar', bar: 'baz' })).toEqual('?foo=bar&bar=baz');
    expect(urls.pathWithParams('http://foo', { foo: 'bar', bar: 'baz' })).toEqual('http://foo?foo=bar&bar=baz');
    expect(urls.pathWithParams('http://foo', {})).toEqual('http://foo?');
  });

  it('should return params from a url', () => {
    expect(urls.paramsFromUrl('')).toEqual({});
    expect(urls.paramsFromUrl('http://foo')).toEqual({});
    expect(urls.paramsFromUrl('http://foo?')).toEqual({});
    expect(urls.paramsFromUrl('http://foo?foo=bar')).toEqual({ foo: 'bar' });
    expect(urls.paramsFromUrl('http://foo?foo=bar%20bar&bar=baz')).toEqual({ foo: 'bar bar', bar: 'baz' });
  });

  it('should ignore the fragment when returning params from a url', () => {
    expect(urls.paramsFromUrl('http://foo?foo=bar#section')).toEqual({ foo: 'bar' });
    expect(urls.paramsFromUrl('http://foo#section?foo=bar')).toEqual({});
  });

  it('should keep question marks in params from a url', () => {
    expect(urls.paramsFromUrl('http://foo?next=/path?id=7')).toEqual({ next: '/path?id=7' });
  });

  it('should return hostname from a url', () => {
    expect(urls.hostnameFromUrl('')).toEqual('');
    expect(urls.hostnameFromUrl('foo')).toEqual('');
    expect(urls.hostnameFromUrl('https://foo')).toEqual('foo');
    expect(urls.hostnameFromUrl('https://foo?')).toEqual('foo');
    expect(urls.hostnameFromUrl('https://foo?foo=bar')).toEqual('foo');
    expect(urls.hostnameFromUrl('https://foo?foo=bar%20bar&bar=baz')).toEqual('foo');
    expect(urls.hostnameFromUrl('https://foo.foo')).toEqual('foo.foo');
    expect(urls.hostnameFromUrl('http://foo')).toEqual('foo');
  });
});
